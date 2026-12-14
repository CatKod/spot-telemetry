/**
 * @file app_cam.c
 * @brief Vong lap ESP32-CAM: nhan `capture` tu S3 -> OCR 2-Pass -> tra ket qua.
 *
 * Contract: contracts/uart-protocol/s3-cam.schema.json
 *
 *   S3 -> CAM : {"type":"capture","req_id":"req_001","flash":false}
 *   CAM -> S3 : {"type":"ocr_result","req_id":"req_001","plate":"51A12345","conf":0.91}
 *   CAM -> S3 : {"type":"ocr_error","req_id":"req_001","error":"...","timeout":false}
 *
 * Mot `capture` ung voi mot luot quet the `rfid`, nen vong lap xu ly tuan tu
 * tung yeu cau. HTTP server va MJPEG stream chay task rieng nen van phuc vu
 * duoc trong luc OCR dang chay (stream tu nhuong qua `s_ocr_in_progress`).
 *
 * `flash` tu S3 la goi y, KHONG phai menh lenh tuyet doi: pipeline 2-Pass tu
 * quyet dinh bat flash dua tren confidence cua Pass 1. Neu S3 da bat flash
 * truoc (vi du anh toi), `flash=true` duoc truyen xuong nhu Pass 1 co flash.
 */

#include "app_cam.h"

#include <stdio.h>
#include <string.h>

#include "cam_core.h"
#include "cam_link.h"
#include "cam_port_ocr.h"
#include "cam_web.h"
#include "cam_wifi.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "app_cam";

/** Mot dong NDJSON toi da. */
#define APP_LINE_MAX 320

static void send_ocr_error(const char *req_id, const char *detail) {
    cam_outcome_t out;
    cam_evaluate(req_id, NULL, 0.0f, false, false, &out);
    if (detail != NULL && detail[0] != '\0') {
        (void)snprintf(out.error, sizeof(out.error), "%s", detail);
    }
    char line[APP_LINE_MAX];
    const size_t n = cam_build_ocr_error(&out, line, sizeof(line));
    if (n > 0) {
        (void)cam_link_send(line, n);
    }
    ESP_LOGW(TAG, "tra %s: ocr_error (%s)", req_id, out.error);
}

static void handle_capture(const char *req_id, bool flash) {
    if (cam_web_ota_in_progress()) {
        /* Camera da bi deinit de ghi Flash: khong the chup trong luc OTA. */
        send_ocr_error(req_id, "ota_in_progress");
        return;
    }

    ESP_LOGI(TAG, "capture %s (flash=%d)", req_id, flash ? 1 : 0);

    cam_ocr_result_t res = {0};
    char reason[CAM_MAX_ERROR] = {0};
    const bool ok = cam_port_ocr_capture(&res, reason, sizeof(reason));

    cam_outcome_t out;
    cam_evaluate(req_id, ok ? res.plate : NULL, res.confidence, ok, false, &out);

    char line[APP_LINE_MAX];
    size_t n = 0;
    if (out.result == CAM_RESULT_OK) {
        n = cam_build_ocr_result(&out, line, sizeof(line));
        ESP_LOGI(TAG, "tra %s: '%s' conf=%.3f flash=%d s1=%lu ms s2=%lu ms", req_id, out.plate,
                 (double)out.confidence, res.flash_used ? 1 : 0, (unsigned long)res.stage1_ms,
                 (unsigned long)res.stage2_ms);
    } else {
        if (reason[0] != '\0') {
            (void)snprintf(out.error, sizeof(out.error), "%s", reason);
        }
        n = cam_build_ocr_error(&out, line, sizeof(line));
        ESP_LOGW(TAG, "tra %s: ocr_error (%s)", req_id, out.error);
    }

    if (n > 0) {
        (void)cam_link_send(line, n);
    }
}

void app_cam_run(void) {
    ESP_LOGI(TAG, "vong lap CAM bat dau (OCR: SpotLPR-V3 INT8, %s)",
             cam_port_ocr_available() ? "co" : "khong co");

    char line[APP_LINE_MAX];
    int64_t last_beat_ms = 0;

    for (;;) {
        /*
         * HEARTBEAT CHU DONG — khong phai "cho S3 hoi roi moi tra loi".
         *
         * Truoc day CAM chi gui frame khi S3 yeu cau `capture`, nen S3 khong
         * bao gio thay CAM online (heartbeat `esp32-cam:{online:false}` du
         * board dang chay hoan hao), va cung khong bao gio hoc duoc MAC cua
         * CAM de mo duong gui. Mot frame `heartbeat` moi 5 s giai quyet ca
         * hai: no chung minh duong ESP-NOW/UART thong, va no la frame dau
         * tien de ben kia hoc duoc peer.
         */
        {
            const int64_t now = xTaskGetTickCount() * portTICK_PERIOD_MS;
            if ((now - last_beat_ms) >= 5000) {
                last_beat_ms = now;
                char beat[96];
                int n = snprintf(beat, sizeof(beat),
                                 "{\"type\":\"heartbeat\",\"uptime\":%ld,\"rssi\":%d}",
                                 (long)(now / 1000), (int)cam_wifi_rssi());
                if (n > 0 && (size_t)n < sizeof(beat)) {
                    (void)cam_link_send(beat, (size_t)n);
                }
            }
        }

        if (!cam_link_poll_line(line, sizeof(line))) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        char req_id[CAM_MAX_REQ_ID];
        bool flash = false;
        if (!cam_parse_capture(line, req_id, sizeof(req_id), &flash)) {
            /* Frame khong phai `capture` — bo qua, khong bao loi. */
            ESP_LOGD(TAG, "bo qua frame: %s", line);
            continue;
        }
        handle_capture(req_id, flash);
    }
}
