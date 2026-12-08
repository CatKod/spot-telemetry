/**
 * @file cam_link.h
 * @brief Duong lien lac CAM <-> S3: UART1 (GPIO14/15) hoac ESP-NOW.
 *
 * Ca hai dau deu gui cung mot dinh dang NDJSON, nen tang nay chi lo viec
 * chuyen byte va hoc MAC cua S3. Parse/serialize nam o `cam_core`.
 *
 * ESP-NOW la duong chinh (khong can day), UART1 la duong du phong khi co day.
 * S3 cung lam dung nhu vay (xem firmware/esp32-s3-gateway/main/port_link_cam.c),
 * nen hai ben gap nhau o ca hai kenh.
 */
#ifndef CAM_LINK_H
#define CAM_LINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Khoi tao UART1 va (neu Wi-Fi da chay) ESP-NOW.
 *
 * @param wifi_ready true neu `app_wifi_start` da chay xong.
 * @return true neu it nhat mot duong hoat dong.
 */
bool cam_link_init(bool wifi_ready);

/**
 * Cho mot dong NDJSON (khong block).
 *
 * @param out      Buffer nhan dong (null terminated).
 * @param out_len  Kich thuoc buffer.
 * @return true neu co dong.
 */
bool cam_link_poll_line(char *out, size_t out_len);

/**
 * Gui mot dong NDJSON cho S3. Thu ESP-NOW truoc (neu da hoc MAC), roi UART1.
 *
 * @param line  Dong JSON (khong kem '\n').
 * @param len   Do dai.
 */
bool cam_link_send(const char *line, size_t len);

/* ---- Wi-Fi ------------------------------------------------------------- */

/**
 * Khoi tao Wi-Fi o che do STA nhung KHONG ket noi AP nao.
 *
 * ESP-NOW can radio bat, khong can ket noi AP. Nhung de bat tay duoc voi S3
 * thi ca hai phai cung kenh: `cam_link_set_channel()` phai duoc goi voi kenh
 * ma S3 dang dung (S3 gui kenh trong frame `capture` dau tien qua UART, hoac
 * nap qua menuconfig).
 */
bool cam_link_wifi_start(void);

/** Ep kenh radio (1..13). */
bool cam_link_set_channel(uint8_t channel);

#ifdef __cplusplus
}
#endif

#endif /* CAM_LINK_H */
