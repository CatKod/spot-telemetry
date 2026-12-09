/**
 * @file chatbot_ui.h
 * @brief Lop glue giua UI EEZ Studio va logic chatbot.
 *
 * Goi tat ca ham trong header nay khi dang giu `lvgl_api_lock` (LVGL khong
 * thread-safe).
 */
#ifndef CHATBOT_UI_H
#define CHATBOT_UI_H

#include <stdbool.h>

#include "chatbot_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Khoi tao UI: tao 3 man, gan su kien cho o nhap, ve bong bong chao.
 * Goi MOT LAN sau khi lv_init() va da co display default.
 */
void chatbot_ui_init(void);

/** Goi moi vong lap LVGL (thay cho ui_tick truc tiep). */
void chatbot_ui_tick(void);

/** UI da san sang chua (an toan de kiem tra truoc khi cap nhat). */
bool chatbot_ui_is_ready(void);

/**
 * Bom context moi tu S3 vao UI: header, bang o do, bang cau hinh.
 *
 * @param ctx Context doc tu frame `ctx`. NULL de bo qua.
 */
void chatbot_ui_apply_context(const p4_context_t *ctx);

/**
 * Hien cau tra loi cuoi cung (sau khi da co `tool_res`).
 *
 * @param text Cau tra loi tieng Viet (ASCII khong dau).
 */
void chatbot_ui_show_reply(const char *text);

/**
 * Hien thi mot dong he thong (vd "Mat ket noi S3") — mau xam, khong phai nguoi dung.
 */
void chatbot_ui_show_notice(const char *text);

/**
 * Doi trang thai S3 o header: "dang ket noi", "da ket noi", "mat ket noi".
 */
void chatbot_ui_set_link(const char *state);

/**
 * Lop glue goi ra ngoai khi chatbot can du lieu tu S3.
 *
 * Hien thuc o `mipi_dsi_lcd_example_main.c` (func UART that).
 *
 * @param tool Tool can goi.
 * @param arg  Tham so (bien so / ma the), co the rong.
 */
void chatbot_ui_request_tool(p4_tool_t tool, const char *arg);

#ifdef __cplusplus
}
#endif

#endif /* CHATBOT_UI_H */
