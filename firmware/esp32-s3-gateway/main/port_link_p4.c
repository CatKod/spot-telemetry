/**
 * @file port_link_p4.c
 * @brief UART2 <-> ESP32-P4: gui `ctx`, tra loi `tool_req`.
 *
 * Contract: contracts/uart-protocol/s3-p4.schema.json
 *
 * `ndjson_build_ctx` khong co trong `uart_ndjson.c` (chi P4 dung), nen phan
 * serialize nam o day. Moi payload deu ghi tay theo contract de khong lech
 * ten truong.
 */

#include "port_link_p4.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"

#include "gateway_pins.h"
#include "parking_core.h"
#include "port_uart.h"
#include "uart_ndjson.h"

#define TAG "link_p4"

#define P4_TIMEOUT_MS 30000

static QueueHandle_t s_queue;
static volatile int64_t s_last_ms;

/* Trang thai cuoi cung da gui — GET_SLOTS doc lai tu day. */
static char s_last_mask[12] = "0000000000";
static int s_last_free = PARKING_SLOT_COUNT;

static int64_t now_ms(void) { return xTaskGetTickCount() * portTICK_PERIOD_MS; }

bool port_link_p4_init(void) {
    if (s_queue == NULL) {
        s_queue = xQueueCreate(8, sizeof(ndjson_frame_t));
        if (s_queue == NULL) {
            return false;
        }
    }
    const port_uart_config_t cfg = {
        .port = UART_P4,
        .tx_pin = PIN_P4_TX,
        .rx_pin = PIN_P4_RX,
        .name = "p4",
    };
    return port_uart_start(&cfg);
}

bool port_link_p4_send_ctx(const char *mask, int free_count, const uint8_t *occupied,
                           int occupied_count, const char *gate) {
    if (mask == NULL) {
        return false;
    }

    (void)snprintf(s_last_mask, sizeof(s_last_mask), "%s", mask);
    s_last_free = free_count;

    /*
     * `occupied` trong contract la mang so o 1..10 (khong phai chi so 0..9),
     * nen phai +1 khi ghi ra.
     */
    char line[UART_NDJSON_MAX_LINE];
    int n = snprintf(line, sizeof(line), "{\"type\":\"ctx\",\"free\":%d,\"occupied\":[",
                     free_count);
    if (n < 0 || (size_t)n >= sizeof(line)) {
        return false;
    }
    for (int i = 0; i < occupied_count; i++) {
        int w = snprintf(line + n, sizeof(line) - (size_t)n, "%s%u", i == 0 ? "" : ",",
                         (unsigned)occupied[i] + 1u);
        if (w < 0 || (size_t)(n + w) >= sizeof(line)) {
            return false;
        }
        n += w;
    }
    int w = snprintf(line + n, sizeof(line) - (size_t)n, "],\"gate\":\"%s\"}",
                     gate != NULL ? gate : "CLOSED");
    if (w < 0 || (size_t)(n + w) >= sizeof(line)) {
        return false;
    }
    n += w;

    return port_uart_send(UART_P4, line, (size_t)n);
}

bool port_link_p4_poll(ndjson_frame_t *out) {
    if (out == NULL) {
        return false;
    }
    if (!port_uart_poll(UART_P4, out)) {
        return false;
    }
    s_last_ms = now_ms();
    return true;
}

bool port_link_p4_answer_tool(const char *req_id, const char *tool, const char *arg) {
    (void)arg;
    if (req_id == NULL || req_id[0] == '\0' || tool == NULL) {
        ESP_LOGW(TAG, "tool_req thieu req_id hoac tool, bo qua");
        return false;
    }

    char line[UART_NDJSON_MAX_LINE];
    int n;

    if (strcmp(tool, "GET_SLOTS") == 0) {
        n = snprintf(line, sizeof(line),
                     "{\"type\":\"tool_res\",\"req_id\":\"%s\",\"ok\":true,"
                     "\"data\":{\"mask\":\"%s\",\"free\":%d}}",
                     req_id, s_last_mask, s_last_free);
    } else if (strcmp(tool, "CHECK_CARD") == 0 || strcmp(tool, "GET_SESSION") == 0) {
        /*
         * Hai tool nay can du lieu Supabase. S3 khong mo ket noi toi Supabase
         * (xem contracts/README), nen chua the tra loi that. Tra ok=false voi
         * ly do ro rang de chatbot noi that voi nguoi dung.
         */
        n = snprintf(line, sizeof(line),
                     "{\"type\":\"tool_res\",\"req_id\":\"%s\",\"ok\":false,"
                     "\"data\":{\"reason\":\"not_implemented\"}}",
                     req_id);
    } else {
        n = snprintf(line, sizeof(line),
                     "{\"type\":\"tool_res\",\"req_id\":\"%s\",\"ok\":false,"
                     "\"data\":{\"reason\":\"unknown_tool\"}}",
                     req_id);
    }

    if (n < 0 || (size_t)n >= sizeof(line)) {
        return false;
    }
    return port_uart_send(UART_P4, line, (size_t)n);
}

bool port_link_p4_online(void) {
    if (s_last_ms == 0) {
        return false;
    }
    return (now_ms() - s_last_ms) < P4_TIMEOUT_MS;
}
