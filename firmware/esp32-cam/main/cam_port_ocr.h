/**
 * @file cam_port_ocr.h
 * @brief Tang OCR — hien tai la stub co y thuc.
 *
 * Chua co engine nhan dien bien so nao chay duoc tren ESP32 classic (240 MHz,
 * 4 MB PSRAM): khong co model ALPR nao duoc phat hanh cho target nay, va
 * `esp-dl` cung khong kem model bien so.
 *
 * Vi vay tang nay KHONG doan bien so. Neu khong co engine that, no bao
 * `has_plate = false` de `cam_core` sinh frame `ocr_error` — S3 se roi vao
 * nhanh fallback (mo cong bang RFID, canh bao Web Admin), dung nhu
 * `contracts/uart-protocol/README.md` muc 5 quy dinh.
 *
 * Doan bien so sai con nguy hiem hon la khong doc duoc: no co the mo cong cho
 * mot bien so khong ton tai.
 */
#ifndef CAM_PORT_OCR_H
#define CAM_PORT_OCR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Co engine OCR that hay khong. Tra false khi build nay. */
bool cam_port_ocr_available(void);

/**
 * Doc bien so tu khung JPEG.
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
