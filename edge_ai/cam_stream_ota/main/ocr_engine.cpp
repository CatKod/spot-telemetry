#include "ocr_engine.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "jpeg_decoder.h"

#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"

static const char *TAG = "ocr_engine";

/* Model INT8 nhung trong Flash rodata qua CMake EMBED_FILES */
extern const uint8_t _binary_spotlpr_tiny_int8_tflite_start[];
extern const uint8_t _binary_spotlpr_tiny_int8_tflite_end[];

/* 37 ky tu (index 1..37) + index 0 = CTC blank -> 38 lop */
static const char *kCharset = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static const int kNumClasses = 38;
static const int kTimeSteps = 32;

/* Arena: thu 128 KB trong DRAM noi truoc; neu DRAM bi phan manh thi dung 384 KB trong PSRAM (du cho esp-nn scratch) */
static const size_t kArenaDramBytes  = 128 * 1024;
static const size_t kArenaPsramBytes = 384 * 1024;

static bool decode_jpeg_to_gray_psram(
    const uint8_t *jpg_buf,
    size_t jpg_len,
    uint8_t **out_gray,
    int *out_w,
    int *out_h
) {
    esp_jpeg_image_cfg_t info_cfg = {};
    info_cfg.indata = (uint8_t *)jpg_buf;
    info_cfg.indata_size = (uint32_t)jpg_len;
    info_cfg.out_format = JPEG_IMAGE_FORMAT_RGB565;
    info_cfg.out_scale = JPEG_IMAGE_SCALE_0;

    esp_jpeg_image_output_t img_info = {};
    if (esp_jpeg_get_image_info(&info_cfg, &img_info) != ESP_OK) {
        ESP_LOGE(TAG, "esp_jpeg_get_image_info that bai");
        return false;
    }

    /* Neu anh >= VGA (640x480), giai ma scale 1/2 -> 320x240 cho nhanh & tiet kiem RAM */
    esp_jpeg_image_scale_t scale = (img_info.width >= 600) ? JPEG_IMAGE_SCALE_1_2 : JPEG_IMAGE_SCALE_0;
    int target_w = (scale == JPEG_IMAGE_SCALE_1_2) ? (img_info.width / 2) : img_info.width;
    int target_h = (scale == JPEG_IMAGE_SCALE_1_2) ? (img_info.height / 2) : img_info.height;
    size_t rgb565_len = (size_t)target_w * (size_t)target_h * 2;
    size_t gray_len = (size_t)target_w * (size_t)target_h;

    uint8_t *rgb565 = (uint8_t *)heap_caps_malloc(rgb565_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!rgb565) {
        rgb565 = (uint8_t *)malloc(rgb565_len);
    }
    uint8_t *gray = (uint8_t *)heap_caps_malloc(gray_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!gray) {
        gray = (uint8_t *)malloc(gray_len);
    }
    if (!rgb565 || !gray) {
        ESP_LOGE(TAG, "Thieu RAM giai ma JPEG (%u bytes)", (unsigned)rgb565_len);
        free(rgb565);
        free(gray);
        return false;
    }

    esp_jpeg_image_cfg_t dec_cfg = {};
    dec_cfg.indata = (uint8_t *)jpg_buf;
    dec_cfg.indata_size = (uint32_t)jpg_len;
    dec_cfg.outbuf = rgb565;
    dec_cfg.outbuf_size = (uint32_t)rgb565_len;
    dec_cfg.out_format = JPEG_IMAGE_FORMAT_RGB565;
    dec_cfg.out_scale = scale;

    esp_jpeg_image_output_t dec_out = {};
    esp_err_t err = esp_jpeg_decode(&dec_cfg, &dec_out);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_jpeg_decode loi: %s", esp_err_to_name(err));
        free(rgb565);
        free(gray);
        return false;
    }

    int pixels = dec_out.width * dec_out.height;
    const uint16_t *p16 = (const uint16_t *)rgb565;
    for (int i = 0; i < pixels; i++) {
        uint16_t v = p16[i];
        uint8_t r = (uint8_t)(((v >> 11) & 0x1F) << 3);
        uint8_t g = (uint8_t)(((v >> 5) & 0x3F) << 2);
        uint8_t b = (uint8_t)((v & 0x1F) << 3);
        /* Chuyen xam ITU-R BT.601 */
        gray[i] = (uint8_t)((77U * r + 150U * g + 29U * b) >> 8);
    }

    free(rgb565);
    *out_gray = gray;
    *out_w = dec_out.width;
    *out_h = dec_out.height;
    return true;
}

static void ctc_greedy_decode_int8(
    const int8_t *logits_q,
    float scale,
    int zero_point,
    char *out_raw,
    size_t out_sz,
    float *out_conf
) {
    size_t pos = 0;
    int prev = 0;
    float run_best = 0.0f;
    float log_sum = 0.0f;
    int char_cnt = 0;

    for (int t = 0; t < kTimeSteps; t++) {
        const int8_t *row = logits_q + t * kNumClasses;
        int best_c = 0;
        int8_t best_q = row[0];
        for (int c = 1; c < kNumClasses; c++) {
            if (row[c] > best_q) {
                best_q = row[c];
                best_c = c;
            }
        }
        float prob = ((float)best_q - (float)zero_point) * scale;
        if (prob < 1e-6f) prob = 1e-6f;
        if (prob > 1.0f) prob = 1.0f;

        if (best_c != 0) {
            if (best_c != prev) {
                if (prev != 0) {
                    log_sum += logf(run_best);
                    char_cnt++;
                }
                if (pos + 1 < out_sz) {
                    /* Index 1..36 la '0'-'9','A'-'Z'; index 37 la 'Đ' -> map 'D' ASCII */
                    out_raw[pos++] = (best_c <= 36) ? kCharset[best_c - 1] : 'D';
                }
                run_best = prob;
            } else if (prob > run_best) {
                run_best = prob;
            }
        } else if (prev != 0) {
            log_sum += logf(run_best);
            char_cnt++;
            run_best = 0.0f;
        }
        prev = best_c;
    }
    if (prev != 0) {
        log_sum += logf(run_best);
        char_cnt++;
    }
    out_raw[pos] = '\0';

    if (char_cnt == 0) {
        *out_conf = 0.0f;
        return;
    }
    float conf = expf(log_sum / (float)char_cnt);
    if (char_cnt < 5) conf *= 0.5f;
    *out_conf = conf;
}

extern "C" bool ocr_engine_run_jpeg(const uint8_t *jpg_buf, size_t jpg_len, ocr_result_t *out) {
    if (!jpg_buf || jpg_len == 0 || !out) return false;
    memset(out, 0, sizeof(*out));

    /* ---- Stage 1: Giai ma JPEG -> Grayscale -> ROI -> Dai 128x32 ---- */
    int64_t t1_start = esp_timer_get_time();
    uint8_t *gray = nullptr;
    int gw = 0, gh = 0;
    if (!decode_jpeg_to_gray_psram(jpg_buf, jpg_len, &gray, &gw, &gh)) {
        return false;
    }

    plate_roi_t roi = {};
    plate_detect_roi_gray(gray, gw, gh, &roi);
    uint8_t *strip = (uint8_t *)heap_caps_malloc(PLATE_STRIP_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!strip) strip = (uint8_t *)malloc(PLATE_STRIP_SIZE);
    if (!strip) {
        free(gray);
        return false;
    }
    bool is2 = plate_crop_to_strip(gray, gw, gh, &roi, strip);
    free(gray);
    int64_t t1_end = esp_timer_get_time();

    out->roi = roi;
    out->is_two_line = is2;
    out->stage1_ms = (uint32_t)((t1_end - t1_start) / 1000LL);

    /* ---- Stage 2: Khoi tao TFLite Micro (uu tien DRAM noi, fallback PSRAM 384 KB) ---- */
    out->free_dram_before = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    size_t largest_dram = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

    uint8_t *arena = nullptr;
    size_t arena_size = 0;
    bool in_dram = false;
    if (largest_dram >= kArenaDramBytes) {
        arena = (uint8_t *)heap_caps_malloc(kArenaDramBytes, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (arena) {
            arena_size = kArenaDramBytes;
            in_dram = true;
        }
    }
    if (!arena) {
        ESP_LOGW(TAG, "DRAM noi khong du khoi lien tuc %u B (largest=%u B) -> dung PSRAM %u B",
                 (unsigned)kArenaDramBytes, (unsigned)largest_dram, (unsigned)kArenaPsramBytes);
        arena = (uint8_t *)heap_caps_malloc(kArenaPsramBytes, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        arena_size = kArenaPsramBytes;
        in_dram = false;
    }
    if (!arena) {
        ESP_LOGE(TAG, "Khong cap phat duoc Tensor Arena");
        free(strip);
        return false;
    }
    out->arena_in_dram = in_dram;

    int64_t t2_start = esp_timer_get_time();
    const tflite::Model *model = tflite::GetModel(_binary_spotlpr_tiny_int8_tflite_start);
    if (model->version() != TFLITE_SCHEMA_VERSION) {
        ESP_LOGE(TAG, "TFLite schema mismatch: %lu != %d", (unsigned long)model->version(), TFLITE_SCHEMA_VERSION);
        free(arena);
        free(strip);
        return false;
    }

    tflite::MicroMutableOpResolver<7> resolver;
    resolver.AddConv2D();
    resolver.AddMaxPool2D();
    resolver.AddPad();
    resolver.AddReshape();
    resolver.AddSoftmax();
    resolver.AddQuantize();
    resolver.AddDequantize();

    tflite::MicroInterpreter interpreter(model, resolver, arena, arena_size);
    if (interpreter.AllocateTensors() != kTfLiteOk) {
        ESP_LOGE(TAG, "AllocateTensors() that bai (arena=%u B)", (unsigned)arena_size);
        free(arena);
        free(strip);
        return false;
    }

    out->arena_used_bytes = (uint32_t)interpreter.arena_used_bytes();

    TfLiteTensor *input = interpreter.input(0);
    TfLiteTensor *output = interpreter.output(0);
    float in_scale = input->params.scale;
    int in_zp = input->params.zero_point;

    int8_t *in_data = input->data.int8;
    for (int i = 0; i < PLATE_STRIP_SIZE; i++) {
        float x_f = ((float)strip[i] / 255.0f) * 2.0f - 1.0f;
        int q = (int)lroundf(x_f / in_scale + (float)in_zp);
        if (q < -128) q = -128;
        if (q > 127) q = 127;
        in_data[i] = (int8_t)q;
    }
    free(strip);

    if (interpreter.Invoke() != kTfLiteOk) {
        ESP_LOGE(TAG, "TFLM Invoke() that bai");
        free(arena);
        return false;
    }

    char raw_plate[24] = {0};
    float raw_conf = 0.0f;
    ctc_greedy_decode_int8(
        output->data.int8,
        output->params.scale,
        output->params.zero_point,
        raw_plate,
        sizeof(raw_plate),
        &raw_conf
    );
    plate_vn_postprocess(raw_plate, raw_conf, out->plate, sizeof(out->plate), &out->confidence);

    int64_t t2_end = esp_timer_get_time();
    out->stage2_ms = (uint32_t)((t2_end - t2_start) / 1000LL);
    free(arena);
    out->free_dram_after = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    out->ok = true;

    ESP_LOGI(TAG,
             "OCR: plate='%s' (raw='%s') conf=%.3f | ROI=[%d,%d,%d,%d] (%s) | "
             "stage1=%lu ms, stage2=%lu ms | free_dram_before=%lu B, arena_used=%lu B (%s)",
             out->plate, raw_plate, (double)out->confidence,
             roi.x0, roi.y0, roi.x1, roi.y1, is2 ? "2L" : "1L",
             (unsigned long)out->stage1_ms, (unsigned long)out->stage2_ms,
             (unsigned long)out->free_dram_before, (unsigned long)out->arena_used_bytes,
             in_dram ? "INTERNAL_DRAM" : "PSRAM");
    return true;
}
