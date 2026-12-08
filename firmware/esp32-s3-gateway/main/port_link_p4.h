/**
 * @file port_link_p4.h
 * @brief Duong UART2 <-> ESP32-P4: gui `ctx` xuong, nhan `tool_req` len.
 *
 * P4 khong co radio rieng, va ESP-NOW qua ESP32-C6 qua esp_hosted con phu
 * thuoc phien ban firmware C6, nen UART2 (GPIO8/9 <-> GPIO32/33) la kenh
 * chinh. Xem docs/pinout-diagram.md muc "Header mo rong 2x13".
 */
#ifndef PORT_LINK_P4_H
#define PORT_LINK_P4_H

#include <stdbool.h>
#include <stdint.h>

#include "uart_ndjson.h"

#ifdef __cplusplus
extern "C" {
#endif

bool port_link_p4_init(void);

/** Gui trang thai bai xuong P4 cho chatbot hien thi. */
bool port_link_p4_send_ctx(const char *mask, int free_count, const uint8_t *occupied,
                           int occupied_count, const char *gate);

/** Lay frame P4 gui len (tool_req), khong block. */
bool port_link_p4_poll(ndjson_frame_t *out);

/**
 * Tra loi `tool_req` bang `tool_res`.
 *
 * `req_id` bat buoc phai co va phai echo dung req_id cua `tool_req` — contract
 * s3-p4 dat no trong `required`. `tool` chi nhan 3 gia tri cua contract:
 * GET_SLOTS / CHECK_CARD / GET_SESSION.
 *
 * GET_SLOTS tra du lieu that tu trang thai da gui gan nhat. Hai tool con lai
 * can Supabase (S3 khong truy cap truc tiep) nen tra ok=false kem ly do —
 * nguoi dung thay chatbot bao chua ho tro thay vi nhan du lieu bia.
 */
bool port_link_p4_answer_tool(const char *req_id, const char *tool, const char *arg);

/** True neu P4 da gui it nhat 1 frame trong 30 s gan nhat. */
bool port_link_p4_online(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_LINK_P4_H */
