/**
 * @file cam_ocr_engine.h
 * @brief Engine OCR bien so SpotLPR-V3 INT8 (TFLite Micro) chay tren ESP32-CAM.
 *
 * Pipeline 2 stage, dung engine da chay that tren board (xem
 * `edge_ai/cam_stream_ota/main/ocr_engine.cpp`):
 *
 *   Stage 1 (thuan C, `cam_plate_preprocess.c`) — JPEG -> Grayscale ->
 *     Weber-contrast ROI detector -> tu tach/gop bien 2 dong -> dai 128x32x1.
 *   Stage 2 (TFLite Micro) — SpotLPR-V3 INT8 (485.5 KB, 4 op) ->
 *     Greedy CTC -> hau xu ly luat bien so VN -> (plate, conf).
 *
 * Bo nho:
 *   - Tensor Arena 108 KB duoc cap phat TRUOC khi Wi-Fi/Camera khoi tao
 *     (`cam_ocr_prealloc_arena()`), de tranh phan manh INTERNAL_DRAM. Fallback
 *     sang PSRAM 256 KB neu DRAM khong con khoi lien tuc du lon.
 *   - Model nam trong Flash rodata (EMBED_FILES), khong ton RAM.
 *
 * Task: moi lan chay mot worker task ghim Core 1 (prio 4) de khong chan
 * Wi-Fi/lwIP/HTTP tren Core 0.
 */
#ifndef CAM_OCR_ENGINE_H
#define CAM_OCR_ENGINE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cam_plate_preprocess.h"

#ifdef __cplusplus
extern "C" {
#endif

typedef struct {
    char plate[24];          /**< Bien so da hau xu ly (khong dau cach). */
    float confidence;        /**< 0..1 */
    bool flash_used;         /**< Pass 2 (co flash) duoc chon. */
    bool is_two_line;        /**< ROI la bien 2 dong. */
    plate_roi_t roi;         /**< ROI tim duoc trong anh goc. */
    uint32_t stage1_ms;      /**< Thoi gian Stage 1 (JPEG decode + ROI). */
    uint32_t stage2_ms;      /**< Thoi gian Stage 2 (Invoke + decode CTC). */
    uint32_t arena_used_bytes;
    uint32_t free_dram_before;
    uint32_t free_dram_after;
    uint32_t free_dram_min;
    bool arena_in_dram;      /**< Arena nam trong INTERNAL_DRAM (khong phai PSRAM). */
    bool ok;
} cam_ocr_result_t;

/**
 * Cap phat truoc Tensor Arena trong INTERNAL_DRAM (108 KB) ngay dau `app_main()`,
 * TRUOC khi khoi tao Wi-Fi & camera.
 */
void cam_ocr_prealloc_arena(void);

/**
 * Chay Stage 1 + Stage 2 tren mot khung JPEG.
 *
 * @param jpg_buf  Du lieu JPEG (khong duoc giai phong trong luc goi).
 * @param jpg_len  Kich thuoc.
 * @param out      Ket qua.
 * @return true neu doc duoc bien so.
 */
bool cam_ocr_run_jpeg(const uint8_t *jpg_buf, size_t jpg_len, cam_ocr_result_t *out);

/** True neu Tensor Arena da san sang. */
bool cam_ocr_ready(void);

#ifdef __cplusplus
}
#endif

#endif /* CAM_OCR_ENGINE_H */
