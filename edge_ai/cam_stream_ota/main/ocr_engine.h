#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "plate_preprocess.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char plate[24];
    float confidence;
    bool flash_used;
    bool is_two_line;
    plate_roi_t roi;
    uint32_t stage1_ms;
    uint32_t stage2_ms;
    uint32_t arena_used_bytes;
    uint32_t free_dram_before;
    uint32_t free_dram_after;
    uint32_t free_dram_min;
    bool arena_in_dram;
    bool ok;
} ocr_result_t;

/**
 * Cap phat truoc Tensor Arena (~96 KB) trong DRAM noi ngay dau app_main()
 * (truoc khi khoi tao Wi-Fi & Camera) de tranh phan manh DRAM.
 */
void ocr_engine_prealloc_arena(void);

/**
 * Giai ma anh JPEG -> Grayscale, chay Stage 1 + Stage 2 (SpotLPR-V4b INT8 TFLM)
 * trong FreeRTOS worker task rieng ghim tren Core 1.
 */
bool ocr_engine_run_jpeg(const uint8_t *jpg_buf, size_t jpg_len, ocr_result_t *out);

#ifdef __cplusplus
}
#endif
