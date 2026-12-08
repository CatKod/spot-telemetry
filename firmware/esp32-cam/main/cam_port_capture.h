/**
 * @file cam_port_capture.h
 * @brief Boc driver camera cua ESP32-CAM (esp32-camera) lai mot cho.
 *
 * Tach khoi `cam_core` de logic OCR/khung tin van test duoc tren host.
 * Phan OCR that (nhan dien bien so) CHUA co engine: xem `cam_port_ocr.h`.
 *
 * LUU Y API: `esp32-camera` cap buffer theo *khung* (`camera_fb_t *`) va doi
 * tra dung khung do, nen tang nay tra ve mot handle mo (khong lo ra
 * `camera_fb_t`). Chup xong BAT BUOC goi `cam_port_capture_release(handle)`;
 * khong tra khung se lam can kien frame buffer va lan chup sau that bai.
 */
#ifndef CAM_PORT_CAPTURE_H
#define CAM_PORT_CAPTURE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Handle mo cho mot khung da chup. */
typedef struct cam_frame cam_frame_t;

/** Khoi tao camera (AI-Thinker, OV2640, JPEG QVGA). */
bool cam_port_capture_init(void);

/**
 * Chup mot khung JPEG.
 *
 * @param flash   Bat den flash LED (GPIO4) trong luc chup.
 * @param out     Nhan handle; NULL neu that bai. Phai release sau khi dung.
 * @return true neu chup duoc.
 */
bool cam_port_capture_jpeg(bool flash, cam_frame_t **out);

/** Du lieu JPEG cua khung. NULL neu handle NULL. */
const uint8_t *cam_frame_data(const cam_frame_t *frame);

/** Kich thuoc JPEG (byte). 0 neu handle NULL. */
size_t cam_frame_size(const cam_frame_t *frame);

/** Tra khung ve driver. Goi dung mot lan cho moi handle. */
void cam_port_capture_release(cam_frame_t *frame);

#ifdef __cplusplus
}
#endif

#endif /* CAM_PORT_CAPTURE_H */
