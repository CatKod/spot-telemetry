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
 */

#include "cam_link.h"

#include <string.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "cam_link";

#define CAM_LINK_TX GPIO_NUM_15
#define CAM_LINK_RX GPIO_NUM_14
#define CAM_LINK_UART UART_NUM_1
#define CAM_LINK_BAUD 115200
#define CAM_LINK_RX_BUF 1024
#define CAM_LINK_TX_BUF 1024

#define CAM_LINE_MAX 320

static QueueHandle_t s_lines;
static bool s_uart_ready;
static bool s_espnow_ready;
static bool s_wifi_ready;

static uint8_t s_peer[6];
static bool s_has_peer;
static uint8_t s_channel = 1;

/* ---- UART -------------------------------------------------------------- */

static void uart_rx_task(void *arg) {
    (void)arg;
    uint8_t buf[256];
    char line[CAM_LINE_MAX];
    size_t line_len = 0;
    bool overflow = false;

    for (;;) {
        int n = uart_read_bytes(CAM_LINK_UART, buf, sizeof(buf), pdMS_TO_TICKS(100));
        if (n <= 0) {
            continue;
        }
        for (int i = 0; i < n; i++) {
            char c = (char)buf[i];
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
    ESP_LOGI(TAG, "UART1 TX=%d RX=%d @%d", (int)CAM_LINK_TX, (int)CAM_LINK_RX, CAM_LINK_BAUD);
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

    if (!s_has_peer) {
        memcpy(s_peer, info->src_addr, 6);
        s_has_peer = true;
        ESP_LOGI(TAG, "hoc duoc MAC S3: %02x:%02x:%02x:%02x:%02x:%02x", s_peer[0], s_peer[1],
                 s_peer[2], s_peer[3], s_peer[4], s_peer[5]);
        esp_now_peer_info_t peer = {0};
        memcpy(peer.peer_addr, s_peer, 6);
        peer.channel = 0;
        peer.encrypt = false;
        if (esp_now_add_peer(&peer) != ESP_OK) {
            ESP_LOGW(TAG, "khong them duoc peer ESP-NOW cho S3");
        }
    } else if (memcmp(info->src_addr, s_peer, 6) != 0) {
        return; /* khong phai S3 cua minh */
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

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        ESP_LOGI(TAG, "Wi-Fi STA start (khong ket noi AP, chi dung ESP-NOW)");
    }
}

bool cam_link_wifi_start(void) {
    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "esp_netif_init: %s", esp_err_to_name(err));
        return false;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "esp_event_loop_create_default: %s", esp_err_to_name(err));
        return false;
    }
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_wifi_init(&init_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_init that bai");
        return false;
    }
    (void)esp_event_handler_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL);

    if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK || esp_wifi_start() != ESP_OK) {
        ESP_LOGE(TAG, "khong start duoc Wi-Fi");
        return false;
    }
    /* Giam cong suat phat de bot nhieu cho camera. Don vi API: 0.25 dBm. */
    const int tx_power_qdbm = 52; /* 13 dBm */
    (void)esp_wifi_set_max_tx_power(tx_power_qdbm);

    s_wifi_ready = true;
    return true;
}

bool cam_link_set_channel(uint8_t channel) {
    if (channel == 0 || !s_wifi_ready) {
        return false;
    }
    if (esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) {
        ESP_LOGW(TAG, "khong dat duoc kenh %u", channel);
        return false;
    }
    s_channel = channel;
    ESP_LOGI(TAG, "ESP-NOW tren kenh %u", channel);
    return true;
}

/* ---- API --------------------------------------------------------------- */

bool cam_link_init(bool wifi_ready) {
    if (s_lines == NULL) {
        s_lines = xQueueCreate(8, CAM_LINE_MAX);
        if (s_lines == NULL) {
            return false;
        }
    }

    s_uart_ready = uart_start();
    if (!s_uart_ready) {
        ESP_LOGW(TAG, "UART1 khong san sang, chi dung ESP-NOW");
    }

    if (wifi_ready && s_wifi_ready) {
        if (esp_now_init() == ESP_OK) {
            esp_now_register_recv_cb(espnow_recv_cb);
            esp_now_register_send_cb(espnow_send_cb);
            s_espnow_ready = true;
            ESP_LOGI(TAG, "ESP-NOW san sang (kenh %u)", s_channel);
        } else {
            ESP_LOGE(TAG, "esp_now_init that bai");
        }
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

    if (s_espnow_ready && s_has_peer) {
        if (esp_now_send(s_peer, (const uint8_t *)line, len) == ESP_OK) {
            /* ESP-NOW la duong chinh; van gui UART neu co day de du phong. */
            if (!s_uart_ready) {
                return true;
            }
        }
    }
    if (s_uart_ready) {
        return uart_send(line, len);
    }
    return false;
}
