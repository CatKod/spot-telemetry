/**
 * @file cam_port_ocr.h
 * @brief Tang OCR 2-Pass Flash-Retry cua ESP32-CAM.
 *
 * Mot yeu cau `capture` tu ESP32-S3 sinh ra toi da hai lan chay engine:
 *
 *   Pass 1 (khong flash) : chup -> SpotLPR-V3 INT8 -> (plate_1, conf_1)
 *   Pass 2 (neu conf_1 < 0.75): bat flash GPIO4 -> cho 150 ms -> bo 2 khung DMA
 *                          cu -> chup -> TAT NGAY GPIO4 (< 400 ms, chong
 *                          brownout board cap USB) -> chay lai engine
 *   Chon ket qua co confidence cao hon.
 *
 * Vi sao tach: Pass 1 luon chay truoc de tiet kiem dien va nhiet; flash chi
 * bat khi anh thieu sang. Nguong 0.75 va cach chon ket qua lay dung theo
 * `docs/edge-ai-ocr-SPEC.md` va `scripts`.
 */
#ifndef CAM_PORT_OCR_H
#define CAM_PORT_OCR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cam_ocr_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Co engine OCR that hay khong (build nay: co, SpotLPR-V3 INT8). */
bool cam_port_ocr_available(void);

/**
 * Chay pipeline 2-Pass day du (chup + OCR) — dung boi `app_cam`.
 *
 * @param out  Ket qua pass tot nhat (da bao gom `flash_used`).
 * @param reason  Ly do that bai (NULL neu thanh cong).
 * @param reason_len Kich thuoc buffer ly do.
 * @return true neu doc duoc bien so.
 */
bool cam_port_ocr_capture(cam_ocr_result_t *out, char *reason, size_t reason_len);

/**
 * Chay engine tren mot khung JPEG co san (khong chup). Dung cho endpoint
 * `/ocr?image=1` hoac khi khung da co trong tay — khong co 2-Pass.
 *
 * @param jpeg        Du lieu JPEG.
 * @param len         Kich thuoc.
 * @param out_plate   Buffer bien so (da chuan hoa, khong dau cach).
 * @param plate_len   Kich thuoc buffer.
 * @param out_conf    Do tin cay 0..1.
 * @param out_reason  Ly do that bai (NULL neu thanh cong).
 * @param reason_len  Kich thuoc buffer ly do.
 * @return true neu doc duoc bien so that.
 */
bool cam_port_ocr_read(const uint8_t *jpeg, size_t len, char *out_plate, size_t plate_len,
                       float *out_conf, char *out_reason, size_t reason_len);

#ifdef __cplusplus
}
#endif

#endif /* CAM_PORT_OCR_H */
