/**
 * @file chatbot_parse.h
 * @brief Parse cac frame P4 nhan duoc tu S3 — portable C.
 *
 * P4 nhan dung 2 loai: `ctx` (context bom dinh ky) va `tool_res` (ket qua tool).
 * `tool_req` do P4 gui di, khong nhan.
 *
 * Contract: contracts/uart-protocol/s3-p4.schema.json
 */
#ifndef CHATBOT_PARSE_H
#define CHATBOT_PARSE_H

#include <stdbool.h>
#include <stddef.h>

#include "chatbot_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Parse frame `ctx`.
 *
 * {"type":"ctx","free":4,"occupied":[1,2,3,5,6,7],"gate":"CLOSED","ts":1702000000}
 *
 * @param line  Mot dong JSON.
 * @param out   Context duoc ghi de (recent_in[] giu nguyen de khong mat lich su).
 * @return true neu la frame ctx hop le.
 */
bool chat_parse_ctx(const char *line, p4_context_t *out);

/**
 * Parse frame `tool_res`.
 *
 * {"type":"tool_res","req_id":"t_001","ok":true,"data":{"free":4}}
 *
 * @param line        Mot dong JSON.
 * @param out_req_id  Nhan `req_id`.
 * @param req_len     Kich thuoc buffer.
 * @param out_ok      Nhan `ok`.
 * @param out_data    Nhan chuoi JSON cua `data` (nguyen van, ke ca ngoac nhon).
 * @param data_len    Kich thuoc buffer.
 * @return true neu la frame tool_res hop le.
 */
bool chat_parse_tool_res(const char *line, char *out_req_id, size_t req_len, bool *out_ok,
                         char *out_data, size_t data_len);

#ifdef __cplusplus
}
#endif

#endif /* CHATBOT_PARSE_H */
