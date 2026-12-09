/**
 * @file port_display.h
 * @brief Màn hình MIPI-DSI 10.1" JD9365 800x1280 trên ESP32-P4 (JC-ESP32P4-M3-DEV).
 *
 * Phần `ui_*` chỉ vẽ nội dung; file này lo MIPI-DSI + LVGL:
 *   - LDO chan 3 @ 2500 mV cấp cho VDD_MIPI_DPHY (bắt buộc trước khi dùng DSI)
 *   - DSI bus 2 lane, 1500 Mbps/lane
 *   - DPI clock 80 MHz -> 800x1280 RGB565 @ ~59 Hz
 *   - LVGL 9.2.2, 2 draw buffer (1/10 màn hình) trong PSRAM
 *
 * TẤT CẢ thông số dưới đây lấy từ driver hãng đi kèm board, không phải suy đoán:
 *   `D:\Esp32\JC-ESP32P4-M3-DEV\1-Demo\ARDUINO-DEMO\jc_esp32p4_m3_lvgl_v8\`
 *     - `src/lcd/esp_lcd_jd9365_10_1.h`  -> bus/DPI macro
 *     - `src/lcd/esp_lcd_jd9365_10_1.c`  -> bảng lệnh init của nhà sản xuất
 *     - `pins_config.h`                  -> LCD_H_RES 800, LCD_V_RES 1280, LCD_RST -1
 *   `D:\Esp32\JC-ESP32P4-M3-DEV\2-Specification\...pdf`: "Maximum support 800*1280".
 *
 * ĐÍNH CHÍNH (2026-12-09): tài liệu firmware trước đây ghi panel là
 * "ST7701S 480x640". Điều đó SAI với board này — toàn bộ tài liệu hãng không
 * có một chữ ST7701 nào, còn JD9365 thì có driver riêng. Màn hình đã không
 * hiển thị gì vì firmware đẩy 480x640 RGB888 qua 1 lane vào một panel
 * 800x1280 RGB565 cần 2 lane. Không có tín hiệu nào khớp.
 */
#ifndef PORT_DISPLAY_H
#define PORT_DISPLAY_H

#include <stdbool.h>

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Kích thước tấm nền thật (JD9365 10.1", hướng dọc). */
#define P4_LCD_H_RES 800
#define P4_LCD_V_RES 1280

/**
 * Khởi tạo MIPI-DSI + LVGL và bắt đầu task LVGL.
 *
 * @return true nếu màn hình sẵn sàng. false thì chatbot vẫn chạy qua console —
 *         mất màn hình không được làm hỏng chức năng chính.
 */
bool p4_display_init(void);

/**
 * Lấy `lv_display_t` để UI tạo widget. NULL nếu init thất bại.
 */
lv_display_t *p4_display_get(void);

/**
 * Chạy một nhịp `lv_timer_handler` dưới khoá LVGL.
 *
 * Task LVGL riêng đã có, nhưng chatbot cần vẽ ngay sau khi có câu trả lời mà
 * không chờ tới nhịp kế tiếp; hàm này cho phép ép vẽ đồng bộ.
 */
void p4_display_refresh_now(void);

/**
 * Khởi động task LVGL.
 *
 * PHẢI gọi SAU khi dựng xong toàn bộ widget. Nếu task chạy trước, nó vừa vẽ
 * vừa tranh khoá với task `main` đang tạo widget — LVGL 9 không thread-safe, và
 * log 2026-12-09 cho thấy đúng hậu quả: `main` quay vòng giữ khoá ≥ 5 giây làm
 * task watchdog bắn "IDLE0 did not reset".
 *
 * An toàn khi gọi nhiều lần.
 */
void p4_display_start(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_DISPLAY_H */
