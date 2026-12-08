/**
 * @file cam_port_ocr.c
 * @brief Tang OCR — stub co y thuc, khong doan bien so.
 *
 * Ly do (xem .work/research-p4-runtime.md va .work/STATE.md):
 *   - Khong co engine ALPR nao duoc phat hanh cho ESP32 classic (240 MHz,
 *     4 MB PSRAM). `esp-dl` khong kem model bien so.
 *   - Tu train + luong tu hoa mot model du de doc bien so Viet Nam la mot
 *     hang muc rieng, chua nam trong pham vi buoc nay.
 *
 * Doan bua con nguy hiem hon la khong doc duoc: mot bien so sai co the mo
 * cong cho mot xe khong ton tai. Vi vay tang nay luon tra `false`, va
 * `app_cam` sinh frame `ocr_error` de S3 roi vao fallback RFID — dung nhu
 * contracts/uart-protocol/README.md muc 5.
 *
 * Khi co engine that, chi can thay than ham `cam_port_ocr_read`.
 */

#include "cam_port_ocr.h"

#include <stdio.h>

bool cam_port_ocr_available(void) { return false; }

bool cam_port_ocr_read(const uint8_t *jpeg, size_t len, char *out_plate, size_t plate_len,
                       float *out_conf, char *out_reason, size_t reason_len) {
    (void)jpeg;
    (void)len;

    if (out_plate != NULL && plate_len > 0) {
        out_plate[0] = '\0';
    }
    if (out_conf != NULL) {
        *out_conf = 0.0f;
    }
    if (out_reason != NULL && reason_len > 0) {
        (void)snprintf(out_reason, reason_len, "ocr_engine_unavailable");
    }
    return false;
}
