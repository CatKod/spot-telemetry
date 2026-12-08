/**
 * @file chatbot_reply.h
 * @brief Sinh cau tra loi tieng Viet tu y dinh + context — portable C.
 *
 * Khong co LLM: cau tra loi la template, du lieu lay tu `p4_context_t` (do S3
 * bom qua frame `ctx`) hoac tu `tool_res`. Moi cau tra loi deu dua tren du
 * lieu that — khong bao gio bia.
 *
 * Cau nao can du lieu dong (GET_SLOTS / CHECK_CARD / GET_SESSION) thi KHONG
 * tra loi ngay: ham tra ve `chat_action_t` bao "phai hoi S3 truoc", app gui
 * `tool_req` roi moi goi lai de render cau tra loi cuoi cung.
 */
#ifndef CHATBOT_REPLY_H
#define CHATBOT_REPLY_H

#include <stdbool.h>
#include <stddef.h>

#include "chatbot_core.h"
#include "chatbot_intent.h"

#ifdef __cplusplus
extern "C" {
#endif

#define CHAT_MAX_REPLY 384

/** Can lam gi tiep theo. */
typedef enum {
    CHAT_ACTION_REPLY = 0,     /**< Da co cau tra loi, hien luon */
    CHAT_ACTION_NEED_TOOL,     /**< Phai hoi S3 truoc khi tra loi */
    CHAT_ACTION_REFUSE,        /**< Tu choi (vd. yeu cau mo cong) */
} chat_action_t;

typedef struct {
    chat_action_t action;
    p4_tool_t tool;      /**< Tool can goi khi action = NEED_TOOL */
    char arg[P4_MAX_ARG];/**< Tham so cho tool (bien so / ma the) */
    char reply[CHAT_MAX_REPLY];
} chat_reply_t;

/**
 * Sinh phan hoi cho mot cau hoi.
 *
 * @param query  Ket qua `chat_parse_query`.
 * @param ctx    Context moi nhat tu S3 (co the NULL neu chua nhan duoc).
 * @param out    Ket qua.
 */
void chat_build_reply(const chat_query_t *query, const p4_context_t *ctx, chat_reply_t *out);

/**
 * Sinh phan hoi khi da co `tool_res` tu S3.
 *
 * @param query    Cau hoi goc.
 * @param ctx      Context moi nhat.
 * @param ok       `ok` cua tool_res.
 * @param data     Chuoi `data` cua tool_res (JSON da serialize).
 * @param out      Ket qua.
 */
void chat_build_reply_with_tool(const chat_query_t *query, const p4_context_t *ctx, bool ok,
                                const char *data, chat_reply_t *out);

#ifdef __cplusplus
}
#endif

#endif /* CHATBOT_REPLY_H */
