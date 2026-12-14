/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file port_link_s3.c
 * @brief UART (GPIO32/33) <-> ESP32-S3: task nhan `ctx`/`tool_res`, gui `tool_req`.
 *
 * Contract: `contracts/uart-protocol/s3-p4.schema.json`.
 *
 * Hai luong du lieu khac nhau ve ban chat nen duoc xu ly khac nhau:
 *
 *  - `ctx` la TRANG THAI, khong phai su kien. Frame moi de nguyen frame cu —
 *    chi can giu ban moi nhat, va bo frame cu khi ban moi den la dung nghia.
 *  - `tool_res` la TRA LOI cho mot cau hoi cu the, phai khop `req_id`. Mot cau
 *    tra loi khong khop thi bi bo, khong duoc dung vao cho cau dang cho.
 *
 * Task nhan khong bao gio chan qua lau: no khong goi model, khong cap phat
 * PSRAM, chi parse roi ghi state. Model chay o task khac, nen khi may dang
 * decode 9 tok/s thi van nhan duoc `ctx` moi.
 */

#include "port_link_s3.h"

#include <stdio.h>
#include <string.h>

#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "driver/uart.h"
#include "esp_log.h"
#include "esp_timer.h"

static const char *TAG = "link_s3";

#define RX_BUF_BYTES   2048   /**< buffer phan cung cua driver */
#define RX_LINE_MAX       P4_LINK_LINE_MAX
#define RX_TASK_STACK  4096
#define RX_TASK_PRIO   5      /**< tren task console, duoi wifi/IDF system */
#define ONLINE_MS      30000

static SemaphoreHandle_t s_tx_lock;      /**< mot writer tai mot thoi diem */
static SemaphoreHandle_t s_ctx_lock;     /**< bao ve s_ctx */
static SemaphoreHandle_t s_res_lock;     /**< bao ve s_pending */
static SemaphoreHandle_t s_res_signal;   /**< bao "tool_res da toi" */

static p4_ctx_t          s_ctx;
static volatile int64_t  s_last_rx_us;
static volatile unsigned s_rx_frames;
static volatile unsigned s_rx_bytes;
static volatile bool     s_started;

/* Mot cau hoi tai mot thoi diem. Model duoc hoi tuan tu, nen mot slot la du va
 * don gian hon mot hang doi — hai cau hoi dong thoi se tranh cung mot KV cache
 * va cau tra loi thu hai chac chan den sau khi ben goi da het kien nhan. */
static struct {
    bool   busy;
    char   req_id[P4_LINK_REQ_ID_MAX];
    bool   ok;
    bool   has_data_free;
    int    data_free;
    char   reason[40];
} s_pending;

static uint32_t s_req_seq;

static int64_t now_us(void) { return esp_timer_get_time(); }

/* ---------------------------------------------------------------- nhan */

static void apply_ctx(const p4_ctx_t *ctx) {
    if (s_ctx_lock == NULL) {
        return;
    }
    xSemaphoreTake(s_ctx_lock, portMAX_DELAY);
    s_ctx = *ctx;
    xSemaphoreGive(s_ctx_lock);

    ESP_LOGI(TAG, "ctx free=%d occupied=%d gate=%s", ctx->free_count, ctx->occupied_count,
             ctx->gate_open ? "OPEN" : "CLOSED");
}

static void apply_tool_res(const p4_link_msg_t *msg) {
    if (s_res_lock == NULL) {
        return;
    }
    xSemaphoreTake(s_res_lock, portMAX_DELAY);
    if (s_pending.busy && strcmp(s_pending.req_id, msg->req_id) == 0) {
        s_pending.ok            = msg->ok;
        s_pending.has_data_free = msg->has_data_free;
        s_pending.data_free     = msg->data_free;
        snprintf(s_pending.reason, sizeof(s_pending.reason), "%s", msg->reason);
        xSemaphoreGive(s_res_signal);
    } else {
        /* Khong khop: cau tra loi cua mot cau hoi da timeout (hoac cua nguoi
         * khac). Bo, va noi ra — mot req_id lech la dau hieu ben S3 doc sai
         * frame, im lang se lam loi nay kho thay hon. */
        ESP_LOGW(TAG, "tool_res req_id=%s khong khop cau dang cho", msg->req_id);
    }
    xSemaphoreGive(s_res_lock);
}

/*
 * Gui mot dong NDJSON sang S3 (khong giu khoa lau).
 *
 * P4 chi GUI khi co `tool_req`, nen S3 khong bao gio thay P4 online. Task nay
 * phat `heartbeat` moi 5 s de `port_link_p4_online()` ben S3 dung.
 */
static void beat_task(void *arg) {
    (void)arg;
    char line[96];
    for (;;) {
        const int64_t now = now_us();
        int n = snprintf(line, sizeof(line),
                         "{\"type\":\"heartbeat\",\"uptime_sec\":%lld,\"node\":\"esp32-p4\"}",
                         (long long)(now / 1000000));
        if (n > 0 && (size_t)n < sizeof(line)) {
            (void)uart_write_bytes(P4_LINK_UART_NUM, line, (size_t)n);
            (void)uart_write_bytes(P4_LINK_UART_NUM, "\n", 1);
        }
        vTaskDelay(pdMS_TO_TICKS(5000));
    }
}

static void rx_task(void *arg) {
    static char  s_buf[RX_LINE_MAX * 2];
    uint8_t      chunk[128];
    size_t       buf_len = 0;

    (void)arg;
    for (;;) {
        int n = uart_read_bytes(P4_LINK_UART_NUM, chunk, sizeof(chunk), pdMS_TO_TICKS(100));
        if (n <= 0) {
            continue;
        }
        s_rx_bytes += (unsigned)n;

        for (int i = 0; i < n; i++) {
            char c = (char)chunk[i];

            if (c == '\r') {
                continue;  /* chi '\n' ket thuc dong, theo contract muc 4.1 */
            }
            if (c == '\n' || buf_len >= sizeof(s_buf) - 1) {
                p4_link_msg_t msg;

                if (buf_len == 0) {
                    continue;
                }
                s_buf[buf_len] = '\0';
                if (p4_link_parse(s_buf, &msg)) {
                    s_rx_frames++;
                    s_last_rx_us = now_us();
                    if (msg.type == P4_LINK_MSG_CTX) {
                        apply_ctx(&msg.ctx);
                    } else if (msg.type == P4_LINK_MSG_TOOL_RES) {
                        apply_tool_res(&msg);
                    }
                } else if (buf_len > 2) {
                    ESP_LOGW(TAG, "bo frame khong parse duoc: %.60s", s_buf);
                }
                buf_len = 0;
                continue;
            }
            s_buf[buf_len++] = c;
        }
    }
}

/* ---------------------------------------------------------------- gui */

static bool tx_line(const char *line, size_t len) {
    if (!s_started || line == NULL || len == 0) {
        return false;
    }
    xSemaphoreTake(s_tx_lock, portMAX_DELAY);
    int w = uart_write_bytes(P4_LINK_UART_NUM, line, len);
    xSemaphoreGive(s_tx_lock);

    if (w != (int)len) {
        ESP_LOGW(TAG, "ghi UART thieu: %d/%u", w, (unsigned)len);
        return false;
    }
    return true;
}

bool port_link_s3_init(void) {
    if (s_started) {
        return true;
    }

    s_tx_lock     = xSemaphoreCreateMutex();
    s_ctx_lock    = xSemaphoreCreateMutex();
    s_res_lock    = xSemaphoreCreateMutex();
    s_res_signal  = xSemaphoreCreateBinary();
    if (!s_tx_lock || !s_ctx_lock || !s_res_lock || !s_res_signal) {
        ESP_LOGE(TAG, "khong tao duoc semaphore");
        return false;
    }
    p4_ctx_reset(&s_ctx);

    const uart_config_t cfg = {
        .baud_rate  = P4_LINK_BAUD,
        .data_bits  = UART_DATA_8_BITS,
        .parity     = UART_PARITY_DISABLE,
        .stop_bits  = UART_STOP_BITS_1,
        .flow_ctrl  = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT,
    };

    esp_err_t err = uart_driver_install(P4_LINK_UART_NUM, RX_BUF_BYTES, 0, 0, NULL, 0);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "uart_driver_install: %s", esp_err_to_name(err));
        return false;
    }
    err = uart_param_config(P4_LINK_UART_NUM, &cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "uart_param_config: %s", esp_err_to_name(err));
        return false;
    }
    err = uart_set_pin(P4_LINK_UART_NUM, P4_LINK_TX_GPIO, P4_LINK_RX_GPIO, UART_PIN_NO_CHANGE,
                       UART_PIN_NO_CHANGE);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "uart_set_pin: %s", esp_err_to_name(err));
        return false;
    }
    /* Goc UART2 GUI khong co dien tro keo: de trong se sinh frame rac tren
     * duong RX khi S3 chua cap nguon. Keo len khi ranh. */
    (void)gpio_pullup_en((gpio_num_t)P4_LINK_RX_GPIO);

    s_started = true;
    if (xTaskCreate(rx_task, "link_s3_rx", RX_TASK_STACK, NULL, RX_TASK_PRIO, NULL) != pdPASS) {
        ESP_LOGE(TAG, "khong tao duoc task nhan");
        s_started = false;
        return false;
    }
    /*
     * Task heartbeat: P4 truoc day chi GUI khi co `tool_req` (tuc la khi nguoi
     * dung hoi), nen S3 luon thay `esp32-p4:{online:false}` du P4 dang chay va
     * dang nhan `ctx` binh thuong. Mot dong `heartbeat` moi 5 s chung minh
     * chieu P4 -> S3 thong va giu `port_link_p4_online()` dung.
     */
    if (xTaskCreate(beat_task, "link_s3_beat", RX_TASK_STACK, NULL, RX_TASK_PRIO, NULL) !=
        pdPASS) {
        ESP_LOGW(TAG, "khong tao duoc task heartbeat (S3 se thay P4 offline)");
    }

    ESP_LOGI(TAG, "UART%d TX=%d RX=%d @ %d bps", P4_LINK_UART_NUM, P4_LINK_TX_GPIO,
             P4_LINK_RX_GPIO, P4_LINK_BAUD);
    return true;
}

/* ------------------------------------------------------------- tra cuu */

void port_link_s3_ctx(p4_ctx_t *out) {
    if (out == NULL) {
        return;
    }
    if (s_ctx_lock == NULL) {
        p4_ctx_reset(out);
        return;
    }
    xSemaphoreTake(s_ctx_lock, portMAX_DELAY);
    *out = s_ctx;
    xSemaphoreGive(s_ctx_lock);
}

bool port_link_s3_have_ctx(void) {
    p4_ctx_t c;

    port_link_s3_ctx(&c);
    return c.valid;
}

bool port_link_s3_tool_call(const char *tool, const char *arg, int timeout_ms, int *out_data_free,
                            char *reason, size_t reason_cap) {
    char line[RX_LINE_MAX];
    char req_id[P4_LINK_REQ_ID_MAX];
    size_t n;
    bool   ok;

    if (out_data_free != NULL) {
        *out_data_free = 0;
    }
    if (reason != NULL && reason_cap > 0) {
        reason[0] = '\0';
    }
    if (!s_started) {
        if (reason != NULL && reason_cap > 0) {
            snprintf(reason, reason_cap, "link_offline");
        }
        return false;
    }

    /* req_id tang dan, khong dung thoi gian: dong ho cua P4 va S3 khong can
     * dong bo, va mot so nguyen don dieu thi khong bao gio trung. */
    xSemaphoreTake(s_res_lock, portMAX_DELAY);
    snprintf(req_id, sizeof(req_id), "t_%04u", (unsigned)(++s_req_seq % 10000u));
    snprintf(s_pending.req_id, sizeof(s_pending.req_id), "%s", req_id);
    s_pending.busy            = true;
    s_pending.ok              = false;
    s_pending.has_data_free   = false;
    s_pending.data_free       = 0;
    s_pending.reason[0]       = '\0';
    xSemaphoreGive(s_res_lock);

    /* Xoa tin hieu cu: mot tool_res den tre tu lan goi truoc (da timeout) se
     * lam lan goi nay "thanh cong" voi du lieu sai neu khong xoa. */
    (void)xSemaphoreTake(s_res_signal, 0);

    n = p4_link_build_tool_req(line, sizeof(line), tool, arg, req_id);
    if (n == 0) {
        xSemaphoreTake(s_res_lock, portMAX_DELAY);
        s_pending.busy = false;
        xSemaphoreGive(s_res_lock);
        if (reason != NULL && reason_cap > 0) {
            snprintf(reason, reason_cap, "bad_tool");
        }
        return false;
    }
    if (!tx_line(line, n)) {
        xSemaphoreTake(s_res_lock, portMAX_DELAY);
        s_pending.busy = false;
        xSemaphoreGive(s_res_lock);
        if (reason != NULL && reason_cap > 0) {
            snprintf(reason, reason_cap, "uart_tx_failed");
        }
        return false;
    }
    ESP_LOGI(TAG, "-> %s", line);

    if (xSemaphoreTake(s_res_signal, pdMS_TO_TICKS(timeout_ms)) != pdTRUE) {
        xSemaphoreTake(s_res_lock, portMAX_DELAY);
        s_pending.busy = false;
        xSemaphoreGive(s_res_lock);
        if (reason != NULL && reason_cap > 0) {
            snprintf(reason, reason_cap, "timeout");
        }
        ESP_LOGW(TAG, "tool_req %s timeout %d ms", req_id, timeout_ms);
        return false;
    }

    xSemaphoreTake(s_res_lock, portMAX_DELAY);
    ok = s_pending.ok;
    if (out_data_free != NULL) {
        *out_data_free = s_pending.has_data_free ? s_pending.data_free : 0;
    }
    if (reason != NULL && reason_cap > 0) {
        snprintf(reason, reason_cap, "%s",
                 s_pending.reason[0] != '\0'
                     ? s_pending.reason
                     : (ok ? "" : "no_data"));
    }
    s_pending.busy = false;
    xSemaphoreGive(s_res_lock);

    ESP_LOGI(TAG, "tool_res %s ok=%d free=%d", req_id, ok ? 1 : 0,
             out_data_free != NULL ? *out_data_free : -1);
    return ok;
}

bool port_link_s3_online(void) {
    int64_t last = s_last_rx_us;

    if (last == 0) {
        return false;
    }
    return (now_us() - last) < (int64_t)ONLINE_MS * 1000;
}

unsigned port_link_s3_rx_frames(void) { return s_rx_frames; }
unsigned port_link_s3_rx_bytes(void) { return s_rx_bytes; }
