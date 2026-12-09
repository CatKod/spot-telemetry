/**
 * @file chatbot_console.c
 * @brief Đọc dòng lệnh từ console UART0 (CH340 trên board, /dev/ttyUSB0 trên Linux).
 *
 * Vì sao KHÔNG dùng USB-Serial-JTAG: trên máy dựng dự án, USB-JTAG của ESP32-P4
 * không tạo COM port (không có driver CDC phù hợp), nên cả log lẫn nhập liệu đều
 * biến mất. UART0 qua CH340 hiện ra ổn định ở mọi máy có driver CH340 — và đó
 * cũng là cổng dùng để nạp firmware, nên chỉ cần một cáp.
 *
 * UART2 (GPIO32/33) vẫn dành riêng cho link ESP32-S3 — xem `chatbot_link.c`.
 * Console dùng UART0, không đụng UART2.
 */

#include "chatbot_console.h"

#include <string.h>

#include "driver/uart.h"
#include "esp_log.h"

static const char *TAG = "chat_console";

#define CONSOLE_UART UART_NUM_0
#define CONSOLE_BAUD 115200
#define CONSOLE_LINE_MAX 128

static char s_line[CONSOLE_LINE_MAX];
static size_t s_len;
static bool s_ready;

bool chat_console_init(void) {
    /*
     * Console IDF đã chiếm UART0 cho log; cài driver riêng để đọc input là cách
     * ESP-IDF khuyến nghị (nhiều example chính thức làm đúng như vậy). Buffer
     * nhỏ là đủ: chỉ đọc ký tự người dùng gõ.
     */
    const uart_config_t cfg = {
        .baud_rate = CONSOLE_BAUD,
        .data_bits = UART_DATA_8_BITS,
        .parity = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    esp_err_t err = uart_driver_install(CONSOLE_UART, 256, 0, 0, NULL, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "uart_driver_install(UART0) that bai: %s", esp_err_to_name(err));
        return false;
    }
    err = uart_param_config(CONSOLE_UART, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "uart_param_config(UART0) that bai: %s", esp_err_to_name(err));
        return false;
    }

    s_len = 0;
    s_ready = true;
    ESP_LOGI(TAG, "go cau hoi qua UART0 (CH340) roi nhan Enter");
    return true;
}

bool chat_console_poll(char *out, size_t out_len) {
    if (!s_ready || out == NULL || out_len == 0) {
        return false;
    }

    unsigned char buf[32];
    const int n = uart_read_bytes(CONSOLE_UART, buf, sizeof(buf), 0);
    if (n <= 0) {
        return false;
    }

    for (int i = 0; i < n; i++) {
        char c = (char)buf[i];
        if (c == '\r' || c == '\n') {
            if (s_len == 0) {
                continue;
            }
            s_line[s_len] = '\0';
            size_t copy = (s_len + 1 > out_len) ? out_len - 1 : s_len;
            memcpy(out, s_line, copy);
            out[copy] = '\0';
            s_len = 0;
            return true;
        }
        /* Backspace: xoá ký tự cuối (chỉ hoạt động với ASCII). */
        if (c == 0x08 || c == 0x7F) {
            if (s_len > 0) {
                s_len--;
            }
            continue;
        }
        if (s_len + 1 < sizeof(s_line)) {
            s_line[s_len++] = c;
        }
    }
    return false;
}
