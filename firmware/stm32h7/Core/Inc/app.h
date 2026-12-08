/**
 * @file app.h
 * @brief Vong lap ung dung STM32H7 — noi core logic voi cac lop port.
 */
#ifndef APP_H
#define APP_H

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Khoi tao toan bo ngoai vi nghiep vu (sau khi CubeMX da init GPIO/SPI/UART).
 * Goi 1 lan trong `main` truoc `app_run`.
 */
void app_init(void);

/** Vong lap vo tan. Khong bao gio tra ve. */
void app_run(void);

#ifdef __cplusplus
}
#endif

#endif /* APP_H */
