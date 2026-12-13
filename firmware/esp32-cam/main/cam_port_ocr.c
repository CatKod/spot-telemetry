/**
 * @file cam_port_ocr.c
 * @brief 2-Pass Adaptive OCR: Pass 1 khong flash, Pass 2 flash GPIO4 neu can.
 *
 * Nguong va thoi gian lay tu `docs/edge-ai-ocr-SPEC.md` va ban da chay that
 * trong `edge_ai/cam_stream_ota/main/cam_web.c` (`cam_port_ocr_read`):
 *
 *   - OCR_FLASH_RETRY_THRESHOLD 0.75  : duoi nguong nay moi bat flash.
 *   - Flash warmup 150 ms             : cam bien phoi sang on dinh.
 *   - Bo 2 khung DMA cu               : khong lay anh con toi.
 *   - Flash toi da 380 ms             : tren 400 ms de brownout board cap USB.
 *
 * Quy tac chon: giu ket qua co confidence cao hon, khong phai "ket qua cua
 * pass sau" — mot lan flash lam anh chay sang co the lam conf tut xuong.
 */

#include "cam_port_ocr.h"

#include <stdio.h>
#include <string.h>

#include "cam_port_capture.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "cam_ocr_pass";

/** Bat flash khi pass 1 duoi nguong nay. */
#define OCR_FLASH_RETRY_THRESHOLD 0.75f

/** Bien so ngan hon nguong nay bi coi la khong dung (VD "1" hay "AB"). */
#define OCR_MIN_PLATE_LEN 5

bool cam_port_ocr_available(void) { return true; }

static bool result_usable(const cam_ocr_result_t *r) {
    if (r == NULL || !r->ok) {
        return false;
    }
    const size_t len = strnlen(r->plate, sizeof(r->plate));
    return len >= OCR_MIN_PLATE_LEN;
}

bool cam_port_ocr_capture(cam_ocr_result_t *out, char *reason, size_t reason_len) {
    if (out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    if (reason != NULL && reason_len > 0) {
        reason[0] = '\0';
    }

    if (!cam_ocr_ready()) {
        cam_ocr_prealloc_arena();
    }
    if (!cam_ocr_ready()) {
        ESP_LOGE(TAG, "Tensor Arena chua san sang");
        if (reason != NULL && reason_len > 0) {
            (void)snprintf(reason, reason_len, "ocr_arena_unavailable");
        }
        return false;
    }

    /* ---- Pass 1: khong flash ---- */
    cam_port_capture_set_flash(false);
    cam_frame_t *frame = NULL;
    if (!cam_port_capture_jpeg(false, &frame)) {
        ESP_LOGE(TAG, "Pass 1: khong chup duoc khung");
        if (reason != NULL && reason_len > 0) {
            (void)snprintf(reason, reason_len, "camera_capture_failed");
        }
        return false;
    }

    cam_ocr_result_t pass1 = {0};
    const bool ok1 = cam_ocr_run_jpeg(cam_frame_data(frame), cam_frame_size(frame), &pass1);
    cam_port_capture_release(frame);

    if (!ok1) {
        ESP_LOGE(TAG, "Pass 1: engine OCR khong tra ket qua");
        if (reason != NULL && reason_len > 0) {
            (void)snprintf(reason, reason_len, "ocr_engine_failed");
        }
        return false;
    }
    pass1.flash_used = false;
    *out = pass1;

    /* ---- Pass 2: chi khi pass 1 yeu ---- */
    if (pass1.confidence >= OCR_FLASH_RETRY_THRESHOLD) {
        ESP_LOGI(TAG, "Pass 1 du tin cay (%.3f >= %.2f), khong can flash",
                 (double)pass1.confidence, (double)OCR_FLASH_RETRY_THRESHOLD);
        return result_usable(out);
    }

    ESP_LOGW(TAG, "Pass 1 conf=%.3f < %.2f -> Pass 2 (Flash GPIO4)", (double)pass1.confidence,
             (double)OCR_FLASH_RETRY_THRESHOLD);

    cam_frame_t *frame2 = NULL;
    /* `cam_port_capture_jpeg(true, ...)` tu bat/tat flash trong cua so < 400 ms. */
    if (!cam_port_capture_jpeg(true, &frame2)) {
        ESP_LOGW(TAG, "Pass 2: khong chup duoc khung co flash");
        return result_usable(out);
    }

    cam_ocr_result_t pass2 = {0};
    const bool ok2 = cam_ocr_run_jpeg(cam_frame_data(frame2), cam_frame_size(frame2), &pass2);
    cam_port_capture_release(frame2);

    if (ok2 && pass2.confidence > pass1.confidence) {
        pass2.flash_used = true;
        *out = pass2;
        ESP_LOGI(TAG, "Chon Pass 2 (flash): '%s' (%.3f > %.3f)", pass2.plate,
                 (double)pass2.confidence, (double)pass1.confidence);
    } else if (ok2) {
        ESP_LOGI(TAG, "Giu Pass 1: '%s' (%.3f >= %.3f)", pass1.plate, (double)pass1.confidence,
                 (double)pass2.confidence);
    }

    if (!result_usable(out)) {
        if (reason != NULL && reason_len > 0) {
            (void)snprintf(reason, reason_len, "no_plate_detected");
        }
        return false;
    }
    return true;
}

bool cam_port_ocr_read(const uint8_t *jpeg, size_t len, char *out_plate, size_t plate_len,
                       float *out_conf, char *out_reason, size_t reason_len) {
    if (out_plate != NULL && plate_len > 0) {
        out_plate[0] = '\0';
    }
    if (out_conf != NULL) {
        *out_conf = 0.0f;
    }
    if (out_reason != NULL && reason_len > 0) {
        out_reason[0] = '\0';
    }
    if (jpeg == NULL || len == 0) {
        if (out_reason != NULL && reason_len > 0) {
            (void)snprintf(out_reason, reason_len, "empty_frame");
        }
        return false;
    }

    cam_ocr_result_t res = {0};
    if (!cam_ocr_run_jpeg(jpeg, len, &res)) {
        if (out_reason != NULL && reason_len > 0) {
            (void)snprintf(out_reason, reason_len, "ocr_engine_failed");
        }
        return false;
    }
    if (!result_usable(&res)) {
        if (out_reason != NULL && reason_len > 0) {
            (void)snprintf(out_reason, reason_len, "no_plate_detected");
        }
        return false;
    }

    if (out_plate != NULL && plate_len > 0) {
        (void)snprintf(out_plate, plate_len, "%s", res.plate);
    }
    if (out_conf != NULL) {
        *out_conf = res.confidence;
    }
    return true;
}
