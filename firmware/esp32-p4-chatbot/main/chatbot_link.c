/**
 * @file chatbot_link.c
 * @brief UART2 toi ESP32-S3.
 */

#include "chatbot_link.h"

#include <stdio.h>
#include <string.h>

#include "driver/uart.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"

static const char *TAG = "chat_link";

#define CHAT_UART UART_NUM_2
#define CHAT_TX_PIN 32 /**< P4 TX -> S3 GPIO9 (RX) */
#define CHAT_RX_PIN 33 /**< P4 RX <- S3 GPIO8 (TX) */
#define CHAT_BAUD 115200
#define CHAT_RX_BUF 1024
#define CHAT_TX_BUF 1024
#define CHAT_LINE_MAX 320

static QueueHandle_t s_lines;
static uint32_t s_req_seq;

static void rx_task(void *arg) {
    (void)arg;
    uint8_t buf[256];
    char line[CHAT_LINE_MAX];
    size_t line_len = 0;
    bool overflow = false;

    for (;;) {
        int n = uart_read_bytes(CHAT_UART, buf, sizeof(buf), pdMS_TO_TICKS(100));
        if (n <= 0) {
            continue;
        }
        for (int i = 0; i < n; i++) {
            char c = (char)buf[i];
            if (c == '\n' || c == '\r') {
                if (!overflow && line_len > 0) {
                    line[line_len] = '\0';
                    if (xQueueSend(s_lines, line, 0) != pdTRUE) {
                        char dropped[CHAT_LINE_MAX];
                        (void)xQueueReceive(s_lines, dropped, 0);
                        (void)xQueueSend(s_lines, line, 0);
                        ESP_LOGW(TAG, "rx queue day, bo frame cu");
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

bool chat_link_init(void) {
    if (s_lines == NULL) {
        s_lines = xQueueCreate(8, CHAT_LINE_MAX);
        if (s_lines == NULL) {
            return false;
        }
    }

    const uart_config_t cfg = {
        .baud_rate = CHAT_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    if (uart_driver_install(CHAT_UART, CHAT_RX_BUF, CHAT_TX_BUF, 0, NULL, 0) != ESP_OK) {
        ESP_LOGE(TAG, "uart_driver_install that bai");
        return false;
    }
    if (uart_param_config(CHAT_UART, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "uart_param_config that bai");
        return false;
    }
    if (uart_set_pin(CHAT_UART, CHAT_TX_PIN, CHAT_RX_PIN, UART_PIN_NO_CHANGE,
                     UART_PIN_NO_CHANGE) != ESP_OK) {
        ESP_LOGE(TAG, "uart_set_pin that bai");
        return false;
    }
    if (xTaskCreate(rx_task, "chat_rx", 4096, NULL, 6, NULL) != pdPASS) {
        ESP_LOGE(TAG, "khong tao duoc task UART");
        return false;
    }

    ESP_LOGI(TAG, "UART2 TX=%d RX=%d @%d", CHAT_TX_PIN, CHAT_RX_PIN, CHAT_BAUD);
    return true;
}

bool chat_link_poll_line(char *out, size_t out_len) {
    if (out == NULL || out_len == 0 || s_lines == NULL) {
        return false;
    }
    if (xQueueReceive(s_lines, out, 0) != pdTRUE) {
        return false;
    }
    out[out_len - 1] = '\0';
    return true;
}

void chat_link_next_req_id(char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return;
    }
    s_req_seq++;
    /* Contract: ^req_[A-Za-z0-9_-]{1,32}$ / s3-p4 dung cung rang buoc. */
    (void)snprintf(out, out_len, "req_t%04u", (unsigned)(s_req_seq % 10000u));
}

bool chat_link_send_tool_req(p4_tool_t tool, const char *arg, const char *req_id) {
    char line[CHAT_LINE_MAX];
    size_t n = p4_build_tool_req(tool, arg, req_id, line, sizeof(line));
    if (n == 0) {
        return false;
    }
    if (uart_write_bytes(CHAT_UART, line, n) < 0) {
        return false;
    }
    if (uart_write_bytes(CHAT_UART, "\n", 1) < 0) {
        return false;
    }
    return uart_wait_tx_done(CHAT_UART, pdMS_TO_TICKS(200)) == ESP_OK;
}
