/**
 * @file cam_ocr_engine.cpp
 * @brief SpotLPR-V3 INT8 (TFLite Micro) — engine OCR bien so cho ESP32-CAM.
 *
 * Nguon goc: `edge_ai/cam_stream_ota/main/ocr_engine.cpp`, da do tren board
 * that (485.5 KB model, 95.9 KB arena INTERNAL_DRAM, ~1.07 s/lan tren Core 1,
 * doc dung `30M4253` 99.6% va `29A60225` 93.9%).
 *
 * Thay doi so voi ban goc chi la dat ten `cam_*` va bat `cam_ocr_ready()` de
 * lop tren (2-Pass Flash-Retry) biet arena co san truoc khi chup.
 */

#include "cam_ocr_engine.h"

#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "esp_attr.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "jpeg_decoder.h"

#include "tensorflow/lite/micro/micro_interpreter.h"
#include "tensorflow/lite/micro/micro_mutable_op_resolver.h"
#include "tensorflow/lite/micro/schema/schema_generated.h"

static const char *TAG = "cam_ocr";

/* Model SpotLPR-V3 clean 4-op INT8 (497 KB) nhung trong Flash rodata. */
extern const uint8_t _binary_spotlpr_v3_clean_int8_tflite_start[];
extern const uint8_t _binary_spotlpr_v3_clean_int8_tflite_end[];

static const char *kCharset = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
static const int kNumClasses = 38;
static const int kTimeSteps = 32;

/* Arena: 108 KB trong DRAM noi, fallback 256 KB PSRAM. */
static const size_t kPreallocDramArena = 108 * 1024;
static const size_t kFallbackPsramArena = 256 * 1024;

static uint8_t *s_arena = nullptr;
static size_t s_arena_size = 0;
static bool s_arena_in_dram = false;

/* Checkpoint RTC giu qua panic/WDT reboot de doc online qua /logs. */
RTC_NOINIT_ATTR static uint32_t s_rtc_magic;
RTC_NOINIT_ATTR static uint32_t s_rtc_ocr_step;
RTC_NOINIT_ATTR static uint32_t s_rtc_arena_used;
RTC_NOINIT_ATTR static uint32_t s_rtc_in_dram;

static void set_ckpt(uint32_t step) {
    s_rtc_magic = 0x504C5234UL;
    s_rtc_ocr_step = step;
}

extern "C" bool cam_ocr_ready(void) { return s_arena != nullptr; }

extern "C" void cam_ocr_prealloc_arena(void) {
    if (s_rtc_magic == 0x504C5234UL) {
        ESP_LOGW(TAG,
                 "Checkpoint OCR truoc reboot: step=%lu, arena_used=%lu B, in_dram=%lu",
                 (unsigned long)s_rtc_ocr_step, (unsigned long)s_rtc_arena_used,
                 (unsigned long)s_rtc_in_dram);
    }
    if (s_arena != nullptr) {
        return;
    }

    const size_t free_dram = heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    const size_t largest = heap_caps_get_largest_free_block(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

    if (largest >= kPreallocDramArena) {
        s_arena = (uint8_t *)heap_caps_aligned_alloc(16, kPreallocDramArena,
                                                     MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
        if (s_arena != nullptr) {
            s_arena_size = kPreallocDramArena;
            s_arena_in_dram = true;
            ESP_LOGI(TAG, "Arena %u KB INTERNAL_DRAM (free=%u B, largest=%u B)",
                     (unsigned)(s_arena_size / 1024), (unsigned)free_dram, (unsigned)largest);
            return;
        }
    }

    s_arena = (uint8_t *)heap_caps_aligned_alloc(16, kFallbackPsramArena,
                                                 MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (s_arena != nullptr) {
        s_arena_size = kFallbackPsramArena;
        s_arena_in_dram = false;
        ESP_LOGW(TAG, "DRAM khong du (largest=%u B) -> Arena PSRAM %u KB", (unsigned)largest,
                 (unsigned)(s_arena_size / 1024));
    } else {
        ESP_LOGE(TAG, "Khong cap duoc Tensor Arena (ca DRAM lan PSRAM)");
    }
}

/* ---- Stage 1: JPEG -> gray --------------------------------------------- */

static bool decode_jpeg_to_gray(const uint8_t *jpg_buf, size_t jpg_len, uint8_t **out_gray,
                                int *out_w, int *out_h) {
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

    /* Anh >=600 px: ha 1/2 de Stage 1 chay nhanh ma van du chi tiet bien so. */
    const esp_jpeg_image_scale_t scale =
        (img_info.width >= 600) ? JPEG_IMAGE_SCALE_1_2 : JPEG_IMAGE_SCALE_0;
    const int target_w = (scale == JPEG_IMAGE_SCALE_1_2) ? (img_info.width / 2) : img_info.width;
    const int target_h = (scale == JPEG_IMAGE_SCALE_1_2) ? (img_info.height / 2) : img_info.height;
    const size_t rgb565_len = (size_t)target_w * (size_t)target_h * 2;
    const size_t gray_len = (size_t)target_w * (size_t)target_h;

    uint8_t *rgb565 = (uint8_t *)heap_caps_malloc(rgb565_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    uint8_t *gray = (uint8_t *)heap_caps_malloc(gray_len, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (rgb565 == nullptr || gray == nullptr) {
        ESP_LOGE(TAG, "Thieu PSRAM giai ma JPEG (%u bytes)", (unsigned)rgb565_len);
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
    if (esp_jpeg_decode(&dec_cfg, &dec_out) != ESP_OK) {
        ESP_LOGE(TAG, "esp_jpeg_decode that bai");
        free(rgb565);
        free(gray);
        return false;
    }

    const int pixels = dec_out.width * dec_out.height;
    const uint16_t *p16 = (const uint16_t *)rgb565;
    for (int i = 0; i < pixels; i++) {
        const uint16_t v = p16[i];
        const uint8_t r = (uint8_t)(((v >> 11) & 0x1F) << 3);
        const uint8_t g = (uint8_t)(((v >> 5) & 0x3F) << 2);
        const uint8_t b = (uint8_t)((v & 0x1F) << 3);
        gray[i] = (uint8_t)((77U * r + 150U * g + 29U * b) >> 8);
    }

    free(rgb565);
    *out_gray = gray;
    *out_w = dec_out.width;
    *out_h = dec_out.height;
    return true;
}

/* ---- Greedy CTC decode -------------------------------------------------- */

static void ctc_greedy_decode_int8(const int8_t *logits_q, float scale, int zero_point,
                                   char *out_raw, size_t out_sz, float *out_conf) {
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
    if (char_cnt < 5) {
        conf *= 0.5f;
    }
    *out_conf = conf;
}

/* ---- Stage 2 ----------------------------------------------------------- */

typedef struct {
    const uint8_t *jpg_buf;
    size_t jpg_len;
    cam_ocr_result_t *out;
    SemaphoreHandle_t done_sem;
    bool result_ok;
} ocr_job_t;

static bool run_tflm(const tflite::Model *model, tflite::MicroOpResolver &resolver, uint8_t *arena,
                     size_t arena_size, bool in_dram, const uint8_t *strip, char *raw_plate,
                     size_t raw_plate_sz, float *raw_conf, uint32_t *out_arena_used) {
    tflite::MicroInterpreter interp(model, resolver, arena, arena_size);
    if (interp.AllocateTensors() != kTfLiteOk) {
        ESP_LOGW(TAG, "AllocateTensors that bai voi %u B (%s)", (unsigned)arena_size,
                 in_dram ? "INTERNAL_DRAM" : "PSRAM");
        return false;
    }

    *out_arena_used = (uint32_t)interp.arena_used_bytes();
    s_rtc_arena_used = *out_arena_used;
    s_rtc_in_dram = in_dram ? 1U : 0U;
    set_ckpt(5);

    TfLiteTensor *input = interp.input(0);
    TfLiteTensor *output = interp.output(0);
    const float in_scale = input->params.scale;
    const int in_zp = input->params.zero_point;

    int8_t *in_data = input->data.int8;
    for (int i = 0; i < PLATE_STRIP_SIZE; i++) {
        const float x_f = ((float)strip[i] / 255.0f) * 2.0f - 1.0f;
        int q = (int)lroundf(x_f / in_scale + (float)in_zp);
        if (q < -128) q = -128;
        if (q > 127) q = 127;
        in_data[i] = (int8_t)q;
    }

    set_ckpt(6);
    if (interp.Invoke() != kTfLiteOk) {
        ESP_LOGE(TAG, "TFLM Invoke that bai");
        return false;
    }
    set_ckpt(7);

    ctc_greedy_decode_int8(output->data.int8, output->params.scale, output->params.zero_point,
                           raw_plate, raw_plate_sz, raw_conf);
    return true;
}

static void ocr_worker_task(void *arg) {
    ocr_job_t *job = (ocr_job_t *)arg;
    cam_ocr_result_t *out = job->out;
    memset(out, 0, sizeof(*out));
    job->result_ok = false;

    if (s_arena == nullptr) {
        cam_ocr_prealloc_arena();
    }
    if (s_arena == nullptr) {
        ESP_LOGE(TAG, "Khong co Tensor Arena");
        xSemaphoreGive(job->done_sem);
        vTaskDelete(nullptr);
        return;
    }

    /* ---- Stage 1 ---- */
    set_ckpt(1);
    const int64_t t1_start = esp_timer_get_time();
    uint8_t *gray = nullptr;
    int gw = 0;
    int gh = 0;
    if (!decode_jpeg_to_gray(job->jpg_buf, job->jpg_len, &gray, &gw, &gh)) {
        xSemaphoreGive(job->done_sem);
        vTaskDelete(nullptr);
        return;
    }
    set_ckpt(2);

    plate_roi_t roi = {};
    plate_detect_roi_gray(gray, gw, gh, &roi);
    set_ckpt(3);

    uint8_t *strip = (uint8_t *)heap_caps_malloc(PLATE_STRIP_SIZE, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (strip == nullptr) {
        free(gray);
        xSemaphoreGive(job->done_sem);
        vTaskDelete(nullptr);
        return;
    }
    const bool is2 = plate_crop_to_strip(gray, gw, gh, &roi, strip);
    free(gray);
    const int64_t t1_end = esp_timer_get_time();
    set_ckpt(4);

    out->roi = roi;
    out->is_two_line = is2;
    out->stage1_ms = (uint32_t)((t1_end - t1_start) / 1000LL);
    out->free_dram_before =
        (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);

    /* ---- Stage 2 ---- */
    const int64_t t2_start = esp_timer_get_time();
    const tflite::Model *model = tflite::GetModel(_binary_spotlpr_v3_clean_int8_tflite_start);
    if (model->version() != TFLITE_SCHEMA_VERSION) {
        ESP_LOGE(TAG, "TFLite schema mismatch (%lu != %d)", (unsigned long)model->version(),
                 TFLITE_SCHEMA_VERSION);
        free(strip);
        xSemaphoreGive(job->done_sem);
        vTaskDelete(nullptr);
        return;
    }

    static tflite::MicroMutableOpResolver<7> resolver;
    static bool resolver_inited = false;
    if (!resolver_inited) {
        resolver.AddConv2D();
        resolver.AddMaxPool2D();
        resolver.AddPad();
        resolver.AddReshape();
        resolver.AddSoftmax();
        resolver.AddQuantize();
        resolver.AddDequantize();
        resolver_inited = true;
    }

    char raw_plate[24] = {0};
    float raw_conf = 0.0f;
    uint32_t arena_used = 0;
    bool active_in_dram = s_arena_in_dram;

    bool tflm_ok = run_tflm(model, resolver, s_arena, s_arena_size, s_arena_in_dram, strip, raw_plate,
                            sizeof(raw_plate), &raw_conf, &arena_used);

    if (!tflm_ok && s_arena_in_dram) {
        /* Arena DRAM khong du: thu ngay PSRAM (cham hon nhung chay duoc). */
        uint8_t *temp_psram = (uint8_t *)heap_caps_aligned_alloc(
            16, kFallbackPsramArena, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (temp_psram != nullptr) {
            active_in_dram = false;
            tflm_ok = run_tflm(model, resolver, temp_psram, kFallbackPsramArena, false, strip,
                               raw_plate, sizeof(raw_plate), &raw_conf, &arena_used);
            free(temp_psram);
        }
    }
    free(strip);

    if (!tflm_ok) {
        xSemaphoreGive(job->done_sem);
        vTaskDelete(nullptr);
        return;
    }

    out->arena_in_dram = active_in_dram;
    out->arena_used_bytes = arena_used;
    plate_vn_postprocess(raw_plate, raw_conf, out->plate, sizeof(out->plate), &out->confidence);

    const int64_t t2_end = esp_timer_get_time();
    out->stage2_ms = (uint32_t)((t2_end - t2_start) / 1000LL);
    out->free_dram_after = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    out->free_dram_min =
        (uint32_t)heap_caps_get_minimum_free_size(MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
    out->ok = true;
    job->result_ok = true;
    set_ckpt(8);

    ESP_LOGI(TAG,
             "OCR[Core1]: '%s' (raw='%s') conf=%.3f | ROI=[%d,%d,%d,%d] (%s) | "
             "s1=%lu ms s2=%lu ms | arena=%lu B (%s) | dram_min=%lu B",
             out->plate, raw_plate, (double)out->confidence, roi.x0, roi.y0, roi.x1, roi.y1,
             is2 ? "2L" : "1L", (unsigned long)out->stage1_ms, (unsigned long)out->stage2_ms,
             (unsigned long)out->arena_used_bytes, active_in_dram ? "INTERNAL_DRAM" : "PSRAM",
             (unsigned long)out->free_dram_min);

    xSemaphoreGive(job->done_sem);
    vTaskDelete(nullptr);
}

extern "C" bool cam_ocr_run_jpeg(const uint8_t *jpg_buf, size_t jpg_len, cam_ocr_result_t *out) {
    if (jpg_buf == nullptr || jpg_len == 0 || out == nullptr) {
        return false;
    }
    memset(out, 0, sizeof(*out));

    ocr_job_t job = {};
    job.jpg_buf = jpg_buf;
    job.jpg_len = jpg_len;
    job.out = out;
    job.done_sem = xSemaphoreCreateBinary();
    if (job.done_sem == nullptr) {
        return false;
    }

    /* Ghim worker len Core 1 (prio 4, stack 16 KB): khong chan Wi-Fi/HTTP Core 0. */
    const BaseType_t created =
        xTaskCreatePinnedToCore(ocr_worker_task, "cam_ocr", 16384, &job, 4, nullptr, 1);
    if (created != pdPASS) {
        vSemaphoreDelete(job.done_sem);
        return false;
    }

    /* 2 pass lien tiep toi da ~3 s; cho 18 s la rong rai. */
    xSemaphoreTake(job.done_sem, pdMS_TO_TICKS(18000));
    vSemaphoreDelete(job.done_sem);
    return job.result_ok;
}
