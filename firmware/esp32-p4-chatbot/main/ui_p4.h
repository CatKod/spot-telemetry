/**
 * @file ui_p4.h
 * @brief Giao dien chat tren man hinh P4 480x640 — LVGL 9.
 *
 * Hai phan:
 *   1. Bang trang thai bai do (so cho trong + 10 o) — cap nhat tu frame `ctx`.
 *   2. Khung chat: cau hoi cua nguoi dung + cau tra loi cua tro ly.
 *
 * Moi ham deu chi ve, khong quyet dinh nghiep vu — quyet dinh nam trong
 * `chatbot_intent` / `chatbot_reply` (da co test host).
 */
#ifndef UI_P4_H
#define UI_P4_H

#include <stdbool.h>

#include "chatbot_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Tao toan bo giao dien. Chi goi sau khi `p4_display_init()` thanh cong.
 */
void ui_p4_create(void);

/**
 * Cap nhat bang trang thai tu context S3 bom sang.
 */
void ui_p4_update_slots(const p4_context_t *ctx);

/**
 * Them mot cap hoi/dap vao khung chat.
 */
void ui_p4_add_exchange(const char *question, const char *answer);

/**
 * Hien mot dong he thong (chao, loi ket noi...) khong phai cau tra loi.
 */
void ui_p4_add_system_line(const char *text);

#ifdef __cplusplus
}
#endif

#endif /* UI_P4_H */
