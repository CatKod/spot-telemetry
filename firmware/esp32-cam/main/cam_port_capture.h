/**
 * @file cam_port_capture.h
 * @brief Boc driver camera cua ESP32-CAM (esp32-camera) lai mot cho.
 *
 * Tach khoi `cam_core` de logic OCR/khung tin van test duoc tren host.
 * Pipeline OCR that nam o `cam_port_ocr.c`.
 *
 * LUU Y API: `esp32-camera` cap buffer theo *khung* (`camera_fb_t *`) va doi
 * tra dung khung do, nen tang nay tra ve mot handle mo (khong lo ra
 * `camera_fb_t`). Chup xong BAT BUOC goi `cam_port_capture_release(handle)`;
 * khong tra khung se lam can kien frame buffer va lan chup sau that bai.
 *
 * MUTEX: mot khung tai mot thoi diem (theo thiet ke driver AI-Thinker), nen
 * moi lan chup duoc tuan tu hoa. MJPEG stream va OCR dung chung driver, nen
 * `cam_port_capture_jpeg()` la diem noi duy nhat — khong ai goi
 * `esp_camera_fb_get()` truc tiep ngoai file .c nay.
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

/**
 * Khoi tao camera (AI-Thinker, OV2640, JPEG QVGA) + chan Flash LED GPIO4.
 *
 * Power-cycle OV2640 qua PWDN (GPIO32) toi da 3 lan: sau SW reset hoac OTA,
 * cam bien co the con o trang thai treo va `esp_camera_init` tra loi. Day la
 * hanh vi da do tren board that, khong phai phong doan.
 *
 * @return true neu camera san sang.
 */
bool cam_port_capture_init(void);

/** True neu camera da khoi tao thanh cong. */
bool cam_port_capture_ready(void);

/**
 * Chup mot khung JPEG.
 *
 * Khi `flash` true: bat GPIO4 -> cho 150 ms on dinh phoi sang -> bo 2 khung
 * DMA cu (tranh anh tre) -> chup -> tat GPIO4 ngay. Tong thoi gian bat sang
 * duoc gioi han duoi 400 ms de chong brownout tren board cap qua USB.
 *
 * @param flash   Bat den flash LED (GPIO4) trong luc chup.
 * @param out     Nhan handle; NULL neu that bai. Phai release sau khi dung.
 * @return true neu chup duoc.
 */
bool cam_port_capture_jpeg(bool flash, cam_frame_t **out);

/**
 * Bat/tat Flash LED thu cong (dung cho endpoint `/flash` khi debug online).
 * Khong tu tat theo thoi gian — nguoi goi chiu trach nhiem.
 */
void cam_port_capture_set_flash(bool on);

/** Bat lai camera SAU khi `esp_camera_deinit()` da duoc goi (OTA). */
bool cam_port_capture_reinit(void);

/** Goi `esp_camera_deinit()` de giai phong DMA truoc khi ghi Flash OTA. */
void cam_port_capture_deinit(void);

/** Du lieu JPEG cua khung. NULL neu handle NULL. */
const uint8_t *cam_frame_data(const cam_frame_t *frame);

/** Kich thuoc JPEG (byte). 0 neu handle NULL. */
size_t cam_frame_size(const cam_frame_t *frame);

/** Tra khung ve driver. Goi dung mot lan cho moi handle. */
void cam_port_capture_release(cam_frame_t *frame);

/** Do phan giai hien tai (FRAMESIZE_* cua esp32-camera). */
int cam_port_capture_framesize(void);

/** Doi do phan giai runtime (QVGA/HVGA/VGA) — tra false neu khong ho tro. */
bool cam_port_capture_set_framesize(int framesize);

#ifdef __cplusplus
}
#endif

#endif /* CAM_PORT_CAPTURE_H */
