/**
 * @file chatbot_core.h
 * @brief Logic chatbot ESP32-P4 — portable C.
 *
 * P4 khong duoc goi Supabase truc tiep. P4 chi:
 *   - nhan `ctx` tu S3 va ghep vao system prompt,
 *   - sinh phan hoi co the chua tag `[CMD:GET_SLOTS]` / `[CMD:CHECK_CARD]` /
 *     `[CMD:GET_SESSION]`,
 *   - gui `tool_req` len S3 va nhan `tool_res` de gan them ket qua.
 *
 * Contract: contracts/uart-protocol/s3-p4.schema.json
 */
#ifndef CHATBOT_CORE_H
#define CHATBOT_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define P4_MAX_SLOTS 10
#define P4_MAX_TOOL 16
#define P4_MAX_REQ_ID 40
#define P4_MAX_ARG 40
#define P4_MAX_PROMPT 256

/** Cong cu chatbot duoc goi. */
typedef enum {
    P4_TOOL_NONE = 0,
    P4_TOOL_GET_SLOTS,
    P4_TOOL_CHECK_CARD,
    P4_TOOL_GET_SESSION,
} p4_tool_t;

/** Context thuc te do S3 bom vao. */
typedef struct {
    int free_slots;
    uint8_t occupied[P4_MAX_SLOTS];
    int occupied_count;
    bool gate_open;
    char recent_in[5][24]; /**< 5 bien so vua vao (dung cho cau hoi "toi vua gui xe luc nao") */
    int recent_in_count;
} p4_context_t;

/**
 * Giai ma tag `[CMD:<TOOL>]` trong phan hoi cua model.
 *
 * @param response Phan hoi cua model.
 * @param out_tool Cong cu tim thay (P4_TOOL_NONE neu khong co).
 * @param out_arg  Do so trong ngoac (vd `CHECK_CARD(1234)` -> "1234").
 */
void p4_parse_tool_tag(const char *response, p4_tool_t *out_tool, char *out_arg,
                       size_t out_arg_len);

/**
 * Doc ten cong tu chuoi (vd "GET_SLOTS" -> P4_TOOL_GET_SLOTS).
 */
p4_tool_t p4_tool_from_name(const char *name);

/**
 * Ghep context vao system prompt.
 *
 * @param ctx      Context thuc te.
 * @param prompt   Buffer dau.
 * @param len      Do dai buffer.
 * @return so byte da ghi (khong ke null).
 */
size_t p4_build_prompt(const p4_context_t *ctx, char *prompt, size_t len);

/**
 * Serialize yeu cau tool thanh frame `tool_req` (P4 -> S3).
 */
size_t p4_build_tool_req(p4_tool_t tool, const char *arg, const char *req_id, char *out,
                         size_t out_len);

/**
 * Serialize ket qua tool thanh frame `tool_res` (S3 -> P4) — ham nay
 * thuoc phia S3 nhung dat cung cho de dung chung contract.
 */
size_t p4_build_tool_res(const char *req_id, bool ok, const char *data_json, char *out,
                         size_t out_len);

#ifdef __cplusplus
}
#endif

#endif /* CHATBOT_CORE_H */
