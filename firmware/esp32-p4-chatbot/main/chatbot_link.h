/**
 * @file chatbot_link.h
 * @brief UART2 <-> ESP32-S3: nhan `ctx` / `tool_res`, gui `tool_req`.
 *
 * Contract: contracts/uart-protocol/s3-p4.schema.json
 *
 * ESP32-P4 khong co radio: khong ESP-NOW, khong Wi-Fi truc tiep (di qua
 * ESP32-C6 bang esp_hosted). UART2 la duong duy nhat toi S3.
 *
 * Chan (docs/pinout-diagram.md muc 2.4): P4 GPIO32 (TX) -> S3 GPIO9 (RX),
 * P4 GPIO33 (RX) <- S3 GPIO8 (TX).
 */
#ifndef CHATBOT_LINK_H
#define CHATBOT_LINK_H

#include <stdbool.h>
#include <stddef.h>

#include "chatbot_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Khoi tao UART2 + task doc. */
bool chat_link_init(void);

/**
 * Cho mot dong NDJSON (khong block).
 *
 * @param out      Buffer nhan dong (null terminated).
 * @param out_len  Kich thuoc buffer.
 */
bool chat_link_poll_line(char *out, size_t out_len);

/** Gui mot `tool_req` cho S3. */
bool chat_link_send_tool_req(p4_tool_t tool, const char *arg, const char *req_id);

/** Sinh `req_id` moi dang `t_0001`. */
void chat_link_next_req_id(char *out, size_t out_len);

#ifdef __cplusplus
}
#endif

#endif /* CHATBOT_LINK_H */
