/**
 * @file chatbot_console.h
 * @brief Nguon cau hoi tam thoi: dong lenh qua USB-Serial-JTAG cua P4.
 *
 * Board `JC-ESP32P4-M3-DEV` co USB-Serial-JTAG, dung duoc ca console log va
 * nhap lieu. Day la duong "go phim tren may tinh" de kiem thu chatbot khi
 * man hinh MIPI-DSI + ban phim cam ung chua xong.
 *
 * Khi co LVGL + keyboard tren man 2.5D, chi can thay ham `chat_console_poll`
 * bang callback cua UI — phan con lai cua app khong doi.
 */
#ifndef CHATBOT_CONSOLE_H
#define CHATBOT_CONSOLE_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Khoi tao driver USB-Serial-JTAG cho duong nhap. */
bool chat_console_init(void);

/**
 * Doc mot dong nguoi dung go (khong block).
 *
 * @param out      Buffer nhan (null terminated, khong kem '\n').
 * @param out_len  Kich thuoc buffer.
 * @return true neu co mot dong hoan chinh.
 */
bool chat_console_poll(char *out, size_t out_len);

#ifdef __cplusplus
}
#endif

#endif /* CHATBOT_CONSOLE_H */
