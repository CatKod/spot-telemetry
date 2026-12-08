/**
 * @file port_link_cam.h
 * @brief Ket noi ESP32-CAM: ESP-NOW la kenh chinh, UART1 la du phong.
 *
 * Vi day CAM<->S3 CHUA CO (xem PLAN-HARDWARE-INTEGRATION.md muc 2.2), ESP-NOW
 * la duong mac dinh. Hai duong cung gui frame NDJSON y het nhau nen phia CAM
 * khong phai biet minh dang noi bang gi.
 */
#ifndef PORT_LINK_CAM_H
#define PORT_LINK_CAM_H

#include <stdbool.h>
#include <stdint.h>

#include "uart_ndjson.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Khoi tao ESP-NOW (sau khi Wi-Fi da co kenh) + UART1 du phong. */
bool port_link_cam_init(void);

/** Goi lai khi AP doi kenh — ESP-NOW phai cung kenh voi peer. */
void port_link_cam_rebind_channel(uint8_t channel);

/** Gui yeu cau chup anh. */
bool port_link_cam_request_capture(const char *req_id, bool flash);

/** Lay frame CAM gui ve (ocr_result / ocr_error), khong block. */
bool port_link_cam_poll(ndjson_frame_t *out);

/** MAC cua CAM da hoc duoc (true khi da nhan it nhat 1 frame). */
bool port_link_cam_has_peer(void);

/** True neu CAM con phan hoi trong 30 s gan nhat. */
bool port_link_cam_online(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_LINK_CAM_H */
