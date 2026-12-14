/**
 * @file port_uart.c
 * @brief UART driver dung chung cho 3 duong lien MCU tren ESP32-S3.
 *
 * Moi UART co 1 task doc rieng, tach dong bang '\n' va dua frame da parse vao
 * FreeRTOS queue. Task gui dung mutex de tranh 2 task chen byte vao nhau.
 *
 * Dung `uart_driver_install` voi RX buffer + FreeRTOS queue cua IDF, thay vi
 * tu viet ring buffer: IDF da xu ly overrun va flush dung trong khi su dung.
 *
 * DEM BYTE RX: moi cong co bo dem `rx_bytes`, in ra trong log khi co byte dau
 * tien. Khong co bo dem nay thi mot duong "im lang" (day long, chan sai,
 * doi chieu TX/RX nguoc) trong y het nhu mot duong "khong co frame" — va rat
 * kho phan biet loi day voi loi parser. Do that: S3 bao `h7_online:false`
 * trong khi ca hai firmware deu dung; bo dem cho thay dung 0 byte, tuc la
 * khong co tin hieu vat ly nao toi chan RX.
 */

#include "port_uart.h"

#include <string.h>

#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define MAX_PORTS 3

static const char *TAG = "port_uart";

typedef struct {
    bool used;
    port_uart_config_t cfg;
    QueueHandle_t frames;
    SemaphoreHandle_t tx_lock;
    volatile unsigned rx_bytes;
} port_state_t;

static port_state_t s_ports[MAX_PORTS];

static port_state_t *find_state(uart_port_t port) {
    for (int i = 0; i < MAX_PORTS; i++) {
        if (s_ports[i].used && s_ports[i].cfg.port == port) {
            return &s_ports[i];
        }
    }
    return NULL;
}

static void rx_task(void *arg) {
    port_state_t *st = (port_state_t *)arg;
    uint8_t buf[256];
    char line[UART_NDJSON_MAX_LINE];
    size_t line_len = 0;
    bool overflow = false;

    for (;;) {
        int n = uart_read_bytes(st->cfg.port, buf, sizeof(buf), pdMS_TO_TICKS(100));
        if (n <= 0) {
            continue;
        }
        /* In lan dau thay byte: chung minh duong vat ly CO tin hieu. */
        if (st->rx_bytes == 0) {
            ESP_LOGI(TAG, "%s: byte dau tien tren RX (duong vat ly thong)", st->cfg.name);
        }
        st->rx_bytes += (unsigned)n;
        for (int i = 0; i < n; i++) {
            char c = (char)buf[i];
            if (c == '\n' || c == '\r') {
                if (!overflow && line_len > 0) {
                    line[line_len] = '\0';
                    ndjson_frame_t frame;
                    if (ndjson_parse_line(line, &frame) && frame.type != NDJSON_UNKNOWN) {
                        /* Queue day thi bo frame cu nhat — khong block task doc. */
                        if (xQueueSend(st->frames, &frame, 0) != pdTRUE) {
                            ndjson_frame_t dropped;
                            (void)xQueueReceive(st->frames, &dropped, 0);
                            (void)xQueueSend(st->frames, &frame, 0);
                            ESP_LOGW(TAG, "%s: rx queue day, bo frame cu", st->cfg.name);
                        }
                    } else {
                        ESP_LOGW(TAG, "%s: frame khong parse duoc", st->cfg.name);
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

bool port_uart_start(const port_uart_config_t *cfg) {
    if (cfg == NULL) {
        return false;
    }
    for (int i = 0; i < MAX_PORTS; i++) {
        if (!s_ports[i].used) {
            s_ports[i].used = true;
            s_ports[i].cfg = *cfg;
            s_ports[i].frames = xQueueCreate(PORT_UART_LINE_QUEUE, sizeof(ndjson_frame_t));
            s_ports[i].tx_lock = xSemaphoreCreateMutex();
            if (s_ports[i].frames == NULL || s_ports[i].tx_lock == NULL) {
                ESP_LOGE(TAG, "%s: khong tao duoc queue/mutex", cfg->name);
                s_ports[i].used = false;
                return false;
            }

            const uart_config_t uart_cfg = {
                .baud_rate = 115200,
                .data_bits = UART_DATA_8_BITS,
                .parity = UART_PARITY_DISABLE,
                .stop_bits = UART_STOP_BITS_1,
                .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
                .source_clk = UART_SCLK_DEFAULT,
            };

            if (uart_driver_install(cfg->port, PORT_UART_RX_BUF, PORT_UART_TX_BUF,
                                    PORT_UART_LINE_QUEUE, NULL, 0) != ESP_OK) {
                ESP_LOGE(TAG, "%s: uart_driver_install that bai", cfg->name);
                s_ports[i].used = false;
                return false;
            }
            if (uart_param_config(cfg->port, &uart_cfg) != ESP_OK ||
                uart_set_pin(cfg->port, cfg->tx_pin, cfg->rx_pin, UART_PIN_NO_CHANGE,
                             UART_PIN_NO_CHANGE) != ESP_OK) {
                ESP_LOGE(TAG, "%s: cau hinh chan that bai", cfg->name);
                s_ports[i].used = false;
                return false;
            }

            char task_name[16];
            (void)snprintf(task_name, sizeof(task_name), "rx_%s", cfg->name);
            if (xTaskCreate(rx_task, task_name, 4096, &s_ports[i], 6, NULL) != pdPASS) {
                ESP_LOGE(TAG, "%s: khong tao duoc task", cfg->name);
                s_ports[i].used = false;
                return false;
            }
            ESP_LOGI(TAG, "%s: TX=%d RX=%d @115200", cfg->name, (int)cfg->tx_pin,
                     (int)cfg->rx_pin);
            return true;
        }
    }
    ESP_LOGE(TAG, "het slot UART (toi da %d)", MAX_PORTS);
    return false;
}

bool port_uart_poll(uart_port_t port, ndjson_frame_t *out) {
    if (out == NULL) {
        return false;
    }
    port_state_t *st = find_state(port);
    if (st == NULL) {
        return false;
    }
    return xQueueReceive(st->frames, out, 0) == pdTRUE;
}

unsigned port_uart_rx_bytes(uart_port_t port) {
    port_state_t *st = find_state(port);
    return st == NULL ? 0u : st->rx_bytes;
}

bool port_uart_send(uart_port_t port, const char *line, size_t len) {
    if (line == NULL || len == 0u) {
        return false;
    }
    port_state_t *st = find_state(port);
    if (st == NULL) {
        return false;
    }
    if (xSemaphoreTake(st->tx_lock, pdMS_TO_TICKS(200)) != pdTRUE) {
        ESP_LOGW(TAG, "%s: khong lay duoc tx lock", st->cfg.name);
        return false;
    }

    bool ok = true;
    if (uart_write_bytes(port, line, len) < 0) {
        ok = false;
    }
    /* Them '\n' neu caller chua co. */
    if (ok && line[len - 1] != '\n') {
        if (uart_write_bytes(port, "\n", 1) < 0) {
            ok = false;
        }
    }
    if (ok) {
        ok = uart_wait_tx_done(port, pdMS_TO_TICKS(100)) == ESP_OK;
    }

    (void)xSemaphoreGive(st->tx_lock);
    if (!ok) {
        ESP_LOGW(TAG, "%s: gui that bai", st->cfg.name);
    }
    return ok;
}

bool port_uart_send_cmd(uart_port_t port, const char *servo, const char *tft_msg,
                        const char *tft_color, bool has_hold_ms, long hold_ms,
                        const char *cmd_id) {
    char line[UART_NDJSON_MAX_LINE];
    size_t n = ndjson_build_cmd(line, sizeof(line), servo, tft_msg, tft_color, has_hold_ms,
                                hold_ms, cmd_id);
    if (n == 0) {
        return false;
    }
    return port_uart_send(port, line, n);
}
