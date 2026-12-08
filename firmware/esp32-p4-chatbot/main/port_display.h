/**
 * @file port_display.h
 * @brief Man hinh 2.8" MIPI-DSI (ST7701S 480x640, 1 lane) tren ESP32-P4.
 *
 * Phan `ui_*` chi ve noi dung; file nay lo MIPI-DSI + LVGL:
 *   - LDO chan 3 @ 2500 mV cap cho PHY
 *   - DSI bus 1 lane, 500 Mbps
 *   - DPI clock 16 MHz -> 480x640 RGB888
 *   - LVGL 9.2.2, draw buffer 2x (1/10 man hinh) trong PSRAM
 *
 * RANG BUOC da kiem chung tu project chay that tren cung board
 * (`D:\Esp32_Project\mipi_dsi`):
 *   - `num_data_lanes` PHAI la 1 du cong DSI co 2 lane. De 2 -> man trang.
 *   - V2 cua tam nen (`WLK2802MIPI-15P-V2`) KHONG co PCA9536, va la RGB888
 *     (V1 la RGB565 + PCA9536 dieu khien reset/backlight).
 *   - Bang lenh init ST7701 phai lay tu nha cung cap tam nen; macro mac dinh
 *     cua component la 480x360 2 lane nen copy nguyen se khong len hinh.
 */
#ifndef PORT_DISPLAY_H
#define PORT_DISPLAY_H

#include <stdbool.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Kich thuoc tam nen. */
#define P4_LCD_H_RES 480
#define P4_LCD_V_RES 640

/**
 * Khoi tao MIPI-DSI + LVGL va bat dau task LVGL.
 *
 * @return true neu man hinh san sang. false thi chatbot van chay qua console —
 *         mat man hinh khong duoc lam hong chuc nang chinh.
 */
bool p4_display_init(void);

/**
 * Lay `lv_display_t` de UI tao widget. NULL neu init that bai.
 */
lv_display_t *p4_display_get(void);

/**
 * Chay mot nhip `lv_timer_handler` duoi khoa LVGL.
 *
 * Task LVGL rieng cua LVGL da co, nhung chatbot can ve ngay sau khi co cau
 * tra loi ma khong cho toi nhip ke tiep; ham nay cho phep ep ve dong bo.
 */
void p4_display_refresh_now(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_DISPLAY_H */
