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
    bool arena_in_dram;
    bool ok;
} ocr_result_t;

/**
 * Giai ma anh JPEG -> Grayscale, chay Stage 1 (ROI + 128x32) va Stage 2 (SpotLPR-V3 INT8 TFLM).
 */
bool ocr_engine_run_jpeg(const uint8_t *jpg_buf, size_t jpg_len, ocr_result_t *out);

#ifdef __cplusplus
}
#endif
