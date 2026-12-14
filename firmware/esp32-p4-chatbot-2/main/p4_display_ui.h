/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file p4_display_ui.h
 * @brief Lop hien thi MIPI DSI ST7701S (480x640 Light Theme) noi vao chatbot Needle2.
 *
 * Moi ham deu thread-safe (tu giu lvgl_api_lock). Goi p4_ui_init() 1 lan trong
 * app_main(); cac ham con lai co the goi tu task console / inference bat ky.
 */
#ifndef P4_DISPLAY_UI_H
#define P4_DISPLAY_UI_H

#include <stdbool.h>
#include "p4_ctx_link.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Khoi dong MIPI DSI ST7701S 480x640 + LVGL 9.2.2 + Light Theme UI. */
bool p4_ui_init(void);

/** Cap nhat dong trang thai phu duoi tieu de man chat (vd "Dang suy nghi..."). */
void p4_ui_set_status(const char *status);

/** Them bong bong cau hoi cua nguoi dung (mau Teal, can phai). */
void p4_ui_add_user_msg(const char *text);

/** Them bong bong tra loi cua tro ly (nen trang vien xam, can trai). */
void p4_ui_add_bot_msg(const char *text);

/** Dong bo trang thai bai do (10 o + thanh lap day + xe vua vao) len UI. */
void p4_ui_sync_ctx(const p4_ctx_t *ctx, bool s3_online);

/** Chuyen man hinh: 1 = chat, 2 = slots, 3 = settings. */
void p4_ui_show_screen(int screen_id);

#ifdef __cplusplus
}
#endif

#endif /* P4_DISPLAY_UI_H */
