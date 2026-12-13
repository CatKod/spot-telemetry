#pragma once

#include <stdbool.h>
#include "ocr_engine.h"

/** Bat hook ghi log vao ring-buffer RAM de xem qua web (/logs) khong can UART. */
void cam_web_init_log_hook(void);

/** Khoi tao OV2640 (AI-Thinker) + den Flash GPIO4. */
bool cam_web_init_camera(void);

/**
 * Pipeline OCR 2-Pass Flash-Retry:
 * - Pass 1: Chup khong flash -> Stage 1 + Stage 2 (SpotLPR-V3 INT8).
 * - Pass 2 (neu conf_1 < 0.75): Bat Flash GPIO4, cho 150ms + bo 2 frame DMA cu,
 *   chup lai, tat ngay GPIO4 (< 400ms), chay lai OCR -> chon ban confidence cao hon.
 */
bool cam_port_ocr_read(ocr_result_t *out);

/**
 * Khoi dong:
 * - Web server port 80: Trang chu (/), chup anh mau (/capture), den flash (/flash), OCR (/ocr), OTA (/ota)
 * - Stream server port 81: MJPEG live stream (/stream)
 */
bool cam_web_start_servers(void);
