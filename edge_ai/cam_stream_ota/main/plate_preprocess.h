#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PLATE_STRIP_W 128
#define PLATE_STRIP_H 32
#define PLATE_STRIP_SIZE (PLATE_STRIP_W * PLATE_STRIP_H)

typedef struct {
    int x0;
    int y0;
    int x1;
    int y1;
} plate_roi_t;

/**
 * Stage 1a: Dinh vi khung bien so (ROI) tu anh xam toan khung (VGA/QVGA).
 * Thuan C, dung Weber-contrast |dx|/col_bg + box-blur tach bien.
 * Can ~40 KB bo nho tam (cap phat trong ham hoac PSRAM neu co).
 */
void plate_detect_roi_gray(const uint8_t *gray, int w, int h, plate_roi_t *out_roi);

/**
 * Stage 1b: Cat ROI, tu tach/gop bien 2 dong (W/H < 2.0) thanh dai chuan 128x32,
 * va keo tuong phan [p2, p98] -> [0, 255].
 * Tra ve true neu la bien 2 dong.
 */
bool plate_crop_to_strip(
    const uint8_t *gray,
    int w,
    int h,
    const plate_roi_t *roi,
    uint8_t out_strip[PLATE_STRIP_SIZE]
);

/**
 * Hau xu ly nhe sau Greedy CTC decode: kiem tra do dai hop le (6..10 ky tu)
 * va luat vi tri chu/so co ban cua bien so Viet Nam (van giu bien dac biet nhu PC3268).
 */
void plate_vn_postprocess(
    const char *raw_plate,
    float raw_conf,
    char *out_plate,
    size_t out_sz,
    float *out_conf
);

#ifdef __cplusplus
}
#endif
