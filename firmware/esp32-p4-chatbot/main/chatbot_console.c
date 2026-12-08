/**
 * @file chatbot_console.c
 * @brief Doc dong lenh tu USB-Serial-JTAG tren ESP32-P4.
 */

#include "chatbot_console.h"

#include <string.h>

#include "driver/usb_serial_jtag.h"
#include "esp_log.h"

static const char *TAG = "chat_console";

#define CONSOLE_LINE_MAX 128

static char s_line[CONSOLE_LINE_MAX];
static size_t s_len;
static bool s_ready;

bool chat_console_init(void) {
    const usb_serial_jtag_driver_config_t cfg = {
        .rx_buffer_size = 1024,
        .tx_buffer_size = 1024,
    };
    if (usb_serial_jtag_driver_install(&cfg) != ESP_OK) {
        ESP_LOGE(TAG, "usb_serial_jtag_driver_install that bai");
        return false;
    }
    s_len = 0;
    s_ready = true;
    ESP_LOGI(TAG, "go cau hoi qua USB-Serial-JTAG roi nhan Enter");
    return true;
}

bool chat_console_poll(char *out, size_t out_len) {
    if (!s_ready || out == NULL || out_len == 0) {
        return false;
    }

    unsigned char buf[32];
    int n = usb_serial_jtag_read_bytes(buf, sizeof(buf), 0);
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
        /* Backspace: xoa ky tu cuoi (chi hoat dong voi ASCII). */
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
