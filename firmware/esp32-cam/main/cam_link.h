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
 *
 * Radio do `cam_wifi.c` quan ly. Tang nay chi DOC kenh hien tai de ESP-NOW
 * trung kenh voi AP ma S3 dang ket noi — doi kenh o day se lam CAM rot khoi
 * mang va mat luon duong OTA.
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
 * Khoi tao UART1 va (neu duoc yeu cau) ESP-NOW tren kenh hien tai.
 *
 * @param espnow_enabled true neu `cam_wifi_start()` da chay va radio san sang.
 * @return true neu it nhat mot duong hoat dong.
 */
bool cam_link_init(bool espnow_enabled);

/**
 * Cho mot dong NDJSON (khong block).
 *
 * @param out      Buffer nhan dong (null terminated).
 * @param out_len  Kich thuoc buffer.
 * @return true neu co dong.
 */
bool cam_link_poll_line(char *out, size_t out_len);

/**
 * Gui mot dong NDJSON cho S3: ESP-NOW (neu da hoc MAC) VA UART1 (neu co day).
 * Gui ca hai de mot duong hong khong lam mat frame.
 *
 * @param line  Dong JSON (khong kem '\n').
 * @param len   Do dai.
 * @return true neu it nhat mot duong gui thanh cong.
 */
bool cam_link_send(const char *line, size_t len);

/** True khi da hoc duoc MAC cua S3 tu frame ESP-NOW dau tien. */
bool cam_link_espnow_peer_known(void);

/** Kenh radio dang dung cho ESP-NOW (0 = chua biet). */
uint8_t cam_link_channel(void);

#ifdef __cplusplus
}
#endif

#endif /* CAM_LINK_H */
