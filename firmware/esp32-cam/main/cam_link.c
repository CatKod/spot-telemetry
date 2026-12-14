/**
 * @file cam_link.c
 * @brief UART1 + ESP-NOW cho ESP32-CAM.
 *
 * Ben S3 (`port_link_cam.c`) gui frame `capture` bang ESP-NOW neu da hoc MAC,
 * khong thi bang UART1. Doi xung lai: CAM nhan tu ca hai, gui ve kenh da hoc.
 *
 * Chan UART1 theo docs/pinout-diagram.md muc 2.3:
 *   CAM GPIO14 (TX) -> S3 GPIO18 (RX)
 *   CAM GPIO15 (RX) <- S3 GPIO17 (TX)
 *
 * VI SAO KHONG TU KHOI TAO WI-FI O DAY:
 *   `cam_wifi.c` la nguoi duy nhat quan ly radio: no lo `esp_netif_init`,
 *   `esp_wifi_init`, `esp_wifi_set_mode`. File nay chi DOC kenh hien tai (de
 *   ESP-NOW cung kenh voi AP cua S3) va dang ky ESP-NOW. Goi `esp_wifi_init`
 *   lan thu hai se tra `ESP_ERR_INVALID_STATE` va ESP-NOW chet im lang.
 */

#include "cam_link.h"

#include <string.h>

#include "cam_wifi.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "sdkconfig.h"

static const char *TAG = "cam_link";

#define CAM_LINK_TX GPIO_NUM_14
#define CAM_LINK_RX GPIO_NUM_15
#define CAM_LINK_UART UART_NUM_1
#define CAM_LINK_BAUD 115200
#define CAM_LINK_RX_BUF 1024
#define CAM_LINK_TX_BUF 1024

#define CAM_LINE_MAX 320

static QueueHandle_t s_lines;
static bool s_uart_ready;
static bool s_espnow_ready;

static uint8_t s_peer[6];
static bool s_has_peer;
static uint8_t s_channel = 1;
static int64_t s_last_rx_ms;

/* ---- UART -------------------------------------------------------------- */

static void uart_rx_task(void *arg) {
    (void)arg;
    uint8_t buf[256];
    char line[CAM_LINE_MAX];
    size_t line_len = 0;
    bool overflow = false;

    for (;;) {
        const int n = uart_read_bytes(CAM_LINK_UART, buf, sizeof(buf), pdMS_TO_TICKS(100));
        if (n <= 0) {
            continue;
        }
        for (int i = 0; i < n; i++) {
            const char c = (char)buf[i];
            if (c == '\n' || c == '\r') {
                if (!overflow && line_len > 0) {
                    line[line_len] = '\0';
                    if (xQueueSend(s_lines, line, 0) != pdTRUE) {
                        char dropped[CAM_LINE_MAX];
                        (void)xQueueReceive(s_lines, dropped, 0);
                        (void)xQueueSend(s_lines, line, 0);
                    }
                }
                line_len = 0;
                overflow = false;
                continue;
            }
            if (overflow || line_len >= (sizeof(line) - 1u)) {
                overflow = true;
                continue;
            }
            line[line_len++] = c;
        }
    }
}

static bool uart_start(void) {
    const uart_config_t cfg = {
        .baud_rate = CAM_LINK_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };
    if (uart_driver_install(CAM_LINK_UART, CAM_LINK_RX_BUF, CAM_LINK_TX_BUF, 0, NULL, 0) !=
        ESP_OK) {
        ESP_LOGE(TAG, "uart_driver_install that bai");
        return false;
    }
    if (uart_param_config(CAM_LINK_UART, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "uart_param_config that bai");
        return false;
    }
    if (uart_set_pin(CAM_LINK_UART, CAM_LINK_TX, CAM_LINK_RX, UART_PIN_NO_CHANGE,
                     UART_PIN_NO_CHANGE) != ESP_OK) {
        ESP_LOGE(TAG, "uart_set_pin that bai");
        return false;
    }
    if (xTaskCreate(uart_rx_task, "cam_uart_rx", 4096, NULL, 6, NULL) != pdPASS) {
        ESP_LOGE(TAG, "khong tao duoc task UART");
        return false;
    }
    ESP_LOGI(TAG, "UART1 TX=GPIO%d RX=GPIO%d @%d", (int)CAM_LINK_TX, (int)CAM_LINK_RX,
             CAM_LINK_BAUD);
    return true;
}

static bool uart_send(const char *line, size_t len) {
    if (uart_write_bytes(CAM_LINK_UART, line, len) < 0) {
        return false;
    }
    if (len == 0 || line[len - 1] != '\n') {
        if (uart_write_bytes(CAM_LINK_UART, "\n", 1) < 0) {
            return false;
        }
    }
    return uart_wait_tx_done(CAM_LINK_UART, pdMS_TO_TICKS(200)) == ESP_OK;
}

/* ---- ESP-NOW ------------------------------------------------------------ */

static void espnow_recv_cb(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
    if (info == NULL || data == NULL || len <= 0 || len >= CAM_LINE_MAX) {
        return;
    }
    s_last_rx_ms = xTaskGetTickCount() * portTICK_PERIOD_MS;

    /*
     * Hoc MAC cua S3 tu frame dau tien VA them peer de tra loi. Truoc day chi
     * hoc khi `!s_has_peer`, nhung DAU TIEN phai gui broadcast moi co frame
     * de hoc (xem `cam_link_send`) — neu khong ca hai dau cung cho nhau.
     */
    if (!s_has_peer || memcmp(info->src_addr, s_peer, 6) != 0) {
        memcpy(s_peer, info->src_addr, 6);
        s_has_peer = true;
        ESP_LOGI(TAG, "hoc duoc MAC S3: %02x:%02x:%02x:%02x:%02x:%02x", s_peer[0], s_peer[1],
                 s_peer[2], s_peer[3], s_peer[4], s_peer[5]);
        if (!esp_now_is_peer_exist(s_peer)) {
            esp_now_peer_info_t peer = {0};
            memcpy(peer.peer_addr, s_peer, 6);
            peer.channel = 0;
            peer.encrypt = false;
            if (esp_now_add_peer(&peer) != ESP_OK) {
                ESP_LOGW(TAG, "khong them duoc peer ESP-NOW cho S3");
            }
        }
    }

    char line[CAM_LINE_MAX];
    memcpy(line, data, (size_t)len);
    line[len] = '\0';

    if (xQueueSend(s_lines, line, 0) != pdTRUE) {
        char dropped[CAM_LINE_MAX];
        (void)xQueueReceive(s_lines, dropped, 0);
        (void)xQueueSend(s_lines, line, 0);
    }
}

static void espnow_send_cb(const wifi_tx_info_t *tx_info, esp_now_send_status_t status) {
    (void)tx_info;
    if (status != ESP_NOW_SEND_SUCCESS) {
        ESP_LOGW(TAG, "gui ESP-NOW that bai");
    }
}

/**
 * Bat ESP-NOW tren kenh hien tai cua radio (kenh AP ma S3 dang dung).
 * Khong tu goi esp_wifi_set_channel tren kenh khac: doi kenh khi STA da vao
 * LAN se lam mat STA va mang OTA.
 */
static bool espnow_start(void) {
    s_channel = cam_wifi_channel();
    if (s_channel == 0) {
        s_channel = (uint8_t)CONFIG_CAM_ESPNOW_CHANNEL;
        ESP_LOGW(TAG, "khong doc duoc kenh radio -> dung kenh cau hinh %u", s_channel);
        if (esp_wifi_set_channel(s_channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) {
            ESP_LOGE(TAG, "khong dat duoc kenh %u", s_channel);
            return false;
        }
    }

    if (esp_now_init() != ESP_OK) {
        ESP_LOGE(TAG, "esp_now_init that bai");
        return false;
    }
    esp_now_register_recv_cb(espnow_recv_cb);
    esp_now_register_send_cb(espnow_send_cb);

    /*
     * Dang ky peer BROADCAST truoc khi hoc duoc MAC cua S3.
     *
     * IDF tu choi `esp_now_send()` toi mot dia chi chua nam trong danh sach
     * peer (tra ESP_ERR_ESPNOW_NOT_FOUND), ke ca dia chi broadcast. Do la ly
     * do truoc day `cam_link_send` phai doi `s_has_peer` moi gui duoc — va vi
     * S3 cung doi hoc MAC truoc, ca hai ben cung cho nhau khong gui gi.
     */
    static const uint8_t k_broadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
    esp_now_peer_info_t bcast = {0};
    memcpy(bcast.peer_addr, k_broadcast, 6);
    bcast.channel = 0; /* kenh hien tai */
    bcast.encrypt = false;
    if (esp_now_add_peer(&bcast) != ESP_OK) {
        ESP_LOGW(TAG, "khong dang ky duoc peer broadcast");
    }

    /* Ha cong suat phat de bot nhieu cho camera & giam nguy co brownout. */
    (void)esp_wifi_set_max_tx_power(CONFIG_ESP_PHY_MAX_WIFI_TX_POWER * 4);

    ESP_LOGI(TAG, "ESP-NOW san sang (kenh %u)", s_channel);
    return true;
}

/* ---- API --------------------------------------------------------------- */

bool cam_link_init(bool espnow_enabled) {
    if (s_lines == NULL) {
        s_lines = xQueueCreate(8, CAM_LINE_MAX);
        if (s_lines == NULL) {
            return false;
        }
    }

#if CONFIG_CAM_UART_FALLBACK
    s_uart_ready = uart_start();
    if (!s_uart_ready) {
        ESP_LOGW(TAG, "UART1 khong san sang, chi dung ESP-NOW");
    }
#else
    s_uart_ready = false;
    ESP_LOGI(TAG, "UART1 tat qua menuconfig (CONFIG_CAM_UART_FALLBACK=n)");
#endif

    if (espnow_enabled) {
        s_espnow_ready = espnow_start();
    }

    return s_uart_ready || s_espnow_ready;
}

bool cam_link_poll_line(char *out, size_t out_len) {
    if (out == NULL || out_len == 0 || s_lines == NULL) {
        return false;
    }
    if (xQueueReceive(s_lines, out, 0) != pdTRUE) {
        return false;
    }
    out[out_len - 1] = '\0';
    return true;
}

bool cam_link_send(const char *line, size_t len) {
    if (line == NULL || len == 0) {
        return false;
    }

    /*
     * BAT TAY ESP-NOW: khi chua biet MAC cua S3 thi gui BROADCAST.
     *
     * Truoc day ham nay `return false` khi `!s_has_peer`, va S3 cung chi gui
     * cho peer da hoc — nen ca hai ben cung doi ben kia gui truoc: khong bao
     * gio co frame dau tien. Gui broadcast la cach duy nhat mot ben chua biet
     * MAC ben kia van tao duoc lien lac. Ben nhan hoc MAC tu `src_addr` (xem
     * `espnow_recv_cb`) roi chuyen sang unicast.
     */
    bool sent = false;
    if (s_espnow_ready) {
        static const uint8_t k_broadcast[6] = {0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF};
        const uint8_t *dst = s_has_peer ? s_peer : k_broadcast;
        if (esp_now_send(dst, (const uint8_t *)line, len) != ESP_OK) {
            ESP_LOGW(TAG, "esp_now_send that bai (%s)", s_has_peer ? "unicast" : "broadcast");
        } else {
            sent = true;
        }
    }
    if (s_uart_ready && uart_send(line, len)) {
        sent = true;
    }
    return sent;
}

bool cam_link_espnow_peer_known(void) { return s_has_peer; }

uint8_t cam_link_channel(void) { return s_channel; }
