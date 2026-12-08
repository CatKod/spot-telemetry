/**
 * @file app_cam.c
 * @brief Vong lap ESP32-CAM.
 *
 * Contract: contracts/uart-protocol/s3-cam.schema.json
 *
 *   S3 -> CAM : {"type":"capture","req_id":"req_001","flash":false}
 *   CAM -> S3 : {"type":"ocr_result","req_id":"req_001","plate":"51A12345","conf":0.91}
 *   CAM -> S3 : {"type":"ocr_error","req_id":"req_001","error":"...","timeout":false}
 *
 * Quy tac (README muc 4.5): mot `capture` cho mot lan `gate_trigger` co
 * `present:true`, nen vong lap chi xu ly tuan tu tung yeu cau.
 *
 * Hien tai `cam_port_ocr_read` luon that bai (chua co engine), nen moi yeu cau
 * sinh `ocr_error` — S3 se roi vao fallback RFID dung nhu thiet ke.
 */

#include "app_cam.h"

#include <stdio.h>
#include <string.h>

#include "cam_core.h"
#include "cam_link.h"
#include "cam_port_capture.h"
#include "cam_port_ocr.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "app_cam";

/** Mot dong NDJSON toi da. */
#define APP_LINE_MAX 320

static void handle_capture(const char *req_id, bool flash) {
    ESP_LOGI(TAG, "capture %s (flash=%d)", req_id, flash ? 1 : 0);

    cam_frame_t *frame = NULL;
    if (!cam_port_capture_jpeg(flash, &frame)) {
        cam_outcome_t out;
        cam_evaluate(req_id, NULL, 0.0f, false, false, &out);
        char line[APP_LINE_MAX];
        size_t n = cam_build_ocr_error(&out, line, sizeof(line));
        if (n > 0) {
            (void)cam_link_send(line, n);
        }
        return;
    }

    char plate[CAM_MAX_PLATE];
    float conf = 0.0f;
    char reason[CAM_MAX_ERROR];
    bool ok = cam_port_ocr_read(cam_frame_data(frame), cam_frame_size(frame), plate,
                               sizeof(plate), &conf, reason, sizeof(reason));
    cam_port_capture_release(frame);

    cam_outcome_t out;
    cam_evaluate(req_id, ok ? plate : NULL, conf, ok, false, &out);

    char line[APP_LINE_MAX];
    size_t n;
    if (out.result == CAM_RESULT_OK) {
        n = cam_build_ocr_result(&out, line, sizeof(line));
    } else {
        /* Ly do that bai tu engine cu the hon ly do chung cua cam_core. */
        if (ok) {
            n = cam_build_ocr_error(&out, line, sizeof(line));
        } else {
            cam_outcome_t detail;
            cam_evaluate(req_id, NULL, 0.0f, false, false, &detail);
            (void)snprintf(detail.error, sizeof(detail.error), "%s",
                           reason[0] != '\0' ? reason : "ocr_failed");
            n = cam_build_ocr_error(&detail, line, sizeof(line));
        }
    }

    if (n > 0) {
        (void)cam_link_send(line, n);
    }
    ESP_LOGI(TAG, "tra %s: %s", req_id,
             out.result == CAM_RESULT_OK ? out.plate : out.error);
}

void app_cam_run(void) {
    ESP_LOGI(TAG, "vong lap CAM bat dau (OCR engine: %s)",
             cam_port_ocr_available() ? "co" : "khong co");

    char line[APP_LINE_MAX];
    for (;;) {
        if (!cam_link_poll_line(line, sizeof(line))) {
            vTaskDelay(pdMS_TO_TICKS(10));
            continue;
        }

        char req_id[CAM_MAX_REQ_ID];
        bool flash = false;
        if (!cam_parse_capture(line, req_id, sizeof(req_id), &flash)) {
            /* Frame khong phai `capture` (vd. nhieu) — bo qua, khong bao loi. */
            ESP_LOGD(TAG, "bo qua frame: %s", line);
            continue;
        }
        handle_capture(req_id, flash);
    }
}
