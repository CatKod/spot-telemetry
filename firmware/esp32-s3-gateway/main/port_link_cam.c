/**
 * @file port_link_cam.c
 * @brief ESP-NOW + UART1 deu huong toi ESP32-CAM.
 *
 * ESP-NOW khong co kenh rieng: no chay tren radio Wi-Fi nen S3 va CAM phai
 * cung kenh voi AP. Sau khi STA ket noi, `esp_wifi_get_channel()` cho kenh
 * thuc te, va ta goi `esp_wifi_set_channel()` de co dinh — neu AP doi kenh,
 * `port_link_cam_rebind_channel` phai duoc goi lai.
 *
 * Chua biet MAC cua CAM truoc khi no gui frame dau tien. Cach lam: bat che do
 * "hoc" — frame ESP-NOW tu bat ky ai cung duoc nhan, va MAC cua nguon duoc ghi
 * lai lam peer. Sau do chi nhan tu MAC do. Day la cach don gian nhat va phu
 * hop voi mang noi bo.
 */

#include "port_link_cam.h"

#include <string.h>

#include "esp_log.h"
#include "esp_mac.h"
#include "esp_now.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "gateway_pins.h"
#include "port_uart.h"
#include "uart_ndjson.h"

#define TAG "link_cam"

#define CAM_FRAME_MAX 250
#define CAM_TIMEOUT_MS 30000

static QueueHandle_t s_rx_queue;
static uint8_t s_peer_mac[6];
static bool s_has_peer;
static bool s_learned;
static volatile int64_t s_last_frame_ms;

/* ---- ESP-NOW ------------------------------------------------------------ */

static void send_cb(const wifi_tx_info_t *tx_info, esp_now_send_status_t status) {
    (void)tx_info;
    if (status != ESP_NOW_SEND_SUCCESS) {
        ESP_LOGW(TAG, "gui ESP-NOW that bai");
    }
}

static void recv_cb(const esp_now_recv_info_t *info, const uint8_t *data, int len) {
    if (info == NULL || data == NULL || len <= 0) {
        return;
    }
    if (len >= CAM_FRAME_MAX) {
        ESP_LOGW(TAG, "frame ESP-NOW qua dai (%d byte)", len);
        return;
    }

    /* Hoc MAC cua CAM tu frame dau tien. */
    if (!s_learned) {
        memcpy(s_peer_mac, info->src_addr, 6);
        s_has_peer = true;
        s_learned = true;
        ESP_LOGI(TAG, "hoc duoc MAC CAM: %02x:%02x:%02x:%02x:%02x:%02x", s_peer_mac[0],
                 s_peer_mac[1], s_peer_mac[2], s_peer_mac[3], s_peer_mac[4], s_peer_mac[5]);
    } else {
        if (memcmp(info->src_addr, s_peer_mac, 6) != 0) {
            return; /* khong phai CAM cua minh */
        }
    }

    char line[CAM_FRAME_MAX + 1];
    memcpy(line, data, (size_t)len);
    line[len] = '\0';

    ndjson_frame_t frame;
    if (ndjson_parse_line(line, &frame) && frame.type != NDJSON_UNKNOWN) {
        s_last_frame_ms = xTaskGetTickCount() * portTICK_PERIOD_MS;
        if (xQueueSend(s_rx_queue, &frame, 0) != pdTRUE) {
            ndjson_frame_t dropped;
            (void)xQueueReceive(s_rx_queue, &dropped, 0);
            (void)xQueueSend(s_rx_queue, &frame, 0);
        }
    } else {
        ESP_LOGW(TAG, "frame CAM khong parse duoc");
    }
}

bool port_link_cam_init(void) {
    if (s_rx_queue == NULL) {
        s_rx_queue = xQueueCreate(8, sizeof(ndjson_frame_t));
        if (s_rx_queue == NULL) {
            return false;
        }
    }

    /*
     * UART1 du phong: khoi tao luon de cam day la chay ngay, khong can build
     * lai firmware. Neu khong co day thi chi ton 2 chan va driver IDF.
     */
    const port_uart_config_t cam_uart = {
        .port = UART_CAM,
        .tx_pin = PIN_CAM_TX,
        .rx_pin = PIN_CAM_RX,
        .name = "cam",
    };
    (void)port_uart_start(&cam_uart);

    if (esp_now_init() != ESP_OK) {
        ESP_LOGE(TAG, "esp_now_init that bai (Wi-Fi chua san sang?)");
        return false;
    }

    uint8_t channel = 0;
    wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
    if (esp_wifi_get_channel(&channel, &second) == ESP_OK) {
        ESP_LOGI(TAG, "ESP-NOW tren kenh %d", channel);
    }

    esp_now_register_send_cb(send_cb);
    esp_now_register_recv_cb(recv_cb);

    /*
     * Khong them peer ngay: chi them sau khi hoc duoc MAC. Neu them peer voi
     * broadcast truoc, ESP-NOW se gui duoc nhung nhan se bi loc.
     */
    return true;
}

void port_link_cam_rebind_channel(uint8_t channel) {
    if (esp_wifi_set_channel(channel, WIFI_SECOND_CHAN_NONE) != ESP_OK) {
        ESP_LOGW(TAG, "khong dat duoc kenh %u", channel);
        return;
    }
    ESP_LOGI(TAG, "ESP-NOW chuyen sang kenh %u", channel);
}

static bool ensure_peer(void) {
    if (!s_has_peer) {
        return false;
    }
    if (esp_now_is_peer_exist(s_peer_mac)) {
        return true;
    }
    esp_now_peer_info_t peer = {0};
    memcpy(peer.peer_addr, s_peer_mac, 6);
    peer.channel = 0; /* 0 = kenh hien tai */
    peer.encrypt = false;
    if (esp_now_add_peer(&peer) != ESP_OK) {
        ESP_LOGE(TAG, "khong them duoc peer ESP-NOW");
        return false;
    }
    return true;
}

bool port_link_cam_request_capture(const char *req_id, bool flash) {
    if (req_id == NULL) {
        return false;
    }
    char line[UART_NDJSON_MAX_LINE];
    size_t n = ndjson_build_capture(line, sizeof(line), req_id, flash);
    if (n == 0) {
        return false;
    }

    /* Thu ESP-NOW truoc (khong can day). */
    if (ensure_peer()) {
        if (esp_now_send(s_peer_mac, (const uint8_t *)line, n) == ESP_OK) {
            return true;
        }
        ESP_LOGW(TAG, "esp_now_send loi, thu UART1");
    }

    /* Du phong: UART1 neu co day. */
    return port_uart_send(UART_CAM, line, n);
}

bool port_link_cam_poll(ndjson_frame_t *out) {
    if (out == NULL) {
        return false;
    }
    if (s_rx_queue != NULL && xQueueReceive(s_rx_queue, out, 0) == pdTRUE) {
        return true;
    }
    /* UART1 du phong — chi co frame khi co day cam. */
    return port_uart_poll(UART_CAM, out);
}

bool port_link_cam_has_peer(void) { return s_has_peer; }

bool port_link_cam_online(void) {
    if (s_last_frame_ms == 0) {
        return false;
    }
    int64_t now = xTaskGetTickCount() * portTICK_PERIOD_MS;
    return (now - s_last_frame_ms) < CAM_TIMEOUT_MS;
}
