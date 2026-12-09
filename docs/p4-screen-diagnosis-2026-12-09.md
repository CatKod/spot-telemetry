# Chẩn đoán màn hình ESP32-P4 — 2026-12-09

> **ĐÍNH CHÍNH (cùng ngày, 21:05).** Bản đầu của tài liệu này kết luận panel là
> **JD9365 800×1280**. **Kết luận đó SAI.** Ảnh chụp board do người dùng gửi cho
> thấy đúng giao diện `example_lvgl_demo_ui()` của `D:\Esp32_Project\mipi_dsi`,
> tức panel là **ST7701S 480×640** và nó **sáng** với cấu hình RGB888 / 1 lane
> 500 Mbps / DPI 16 MHz. Chi tiết bằng chứng + cách sửa: xem
> `firmware/esp32-p4-chatbot/MODULE.md`.

## Tóm tắt một dòng (đã đính chính)

Panel là **ST7701S 480×640 RGB888**, không phải JD9365. Firmware dựng lại theo
`D:\Esp32_Project\mipi_dsi` build ra binary **565 824 B** khớp từng byte với bản
đã chạy được; sau đó UI EEZ Studio thay demo nên binary hiện tại là
**612 320 B** (khác biệt là UI, không phải tầng hiển thị).

> Bản build hiện tại **đã được nạp lên board** và màn hình hiển thị đúng.

## 1. Panel nào — bằng chứng quyết định

| Nguồn | Nói gì | Trọng lượng |
| :--- | :--- | :--- |
| `D:\Esp32_Project\mipi_dsi\build\mipi_dsi_panel.bin` | Build 20:53, **565 824 B** | Khớp từng byte với binary dựng lại ở giai đoạn 1 |
| `.../build/config/sdkconfig.json` | `EXAMPLE_LCD_USE_ST7701 = true`, `LV_COLOR_DEPTH = 24` | Chứng minh nhánh code đã chạy |
| `1-Demo/ARDUINO-DEMO/.../pins_config.h` | `LCD_H_RES 800`, `LCD_V_RES 1280` | **Chỉ là driver demo của hãng cho một tấm nền khác** — không phải tấm đang cắm |
| `.../src/lcd/esp_lcd_jd9365_10_1.c` | Bảng lệnh JD9365 | Cùng lý do trên |

**Sai lầm của bản đầu:** coi thư mục driver demo của hãng là mô tả đúng phần cứng
đang cắm. Driver demo là hướng dẫn cho *một* tấm nền cụ thể, không phải chứng từ
cho tấm nền trên bàn.

## 2. Vì sao firmware cũ vẫn tối dù tham số đúng

Bản cũ (`port_display.c` trước khi dựng lại) cấu hình **1 lane 500 Mbps, DPI
16 MHz, 480×640** — những con số này **vốn đúng**. Nó tối vì ba khác biệt ngoài
bảng tham số:

1. **Driver tự viết** thay vì `espressif/esp_lcd_st7701` v1.1.5 với `init_cmds`
   của tấm nền. Thiếu bảng lệnh khởi tạo thì panel không ra hình dù timing đúng.
2. **Thiếu `esp_lcd_panel_disp_sleep(false)` + `esp_lcd_panel_disp_on_off(true)`**
   sau `esp_lcd_panel_init()` — bản tham chiếu có gọi, panel không gọi thì ở
   trạng thái sleep.
3. Không có mốc so sánh "cùng phần cứng, cùng firmware" vì bản cũ dựng UI riêng.

Kết luận: vấn đề nằm ở **driver + thứ tự init**, không phải ở phần cứng.

## 3. Những dấu hiệu trước đây bị diễn giải sai

| Dấu hiệu (từ firmware cũ) | Diễn giải cũ (sai) | Sự thật đã kiểm chứng |
| :--- | :--- | :--- |
| `I2C1: 2 thiet bi` chỉ có 0x18, 0x38, không có 0x45 | "chip đèn nền chết" | Bản chạy được **không mở bus I2C nào cho màn hình** khi ở nhánh V2: `example_init_pca9536()` chỉ được gọi trong `#if OLIMEX_MIPI_LCD_VERSION == 1`. Vắng 0x45 vì vậy không nói gì về phần cứng |
| `jd9365: LCD ID: FF FF FF` | "panel không trả ID" | Đó là driver vendor chép từ driver demo Arduino của hãng, viết cho tấm 10.1" 800×1280. ST7701S không đi qua đường đọc ID đó, nên `FF FF FF` là kết quả mong đợi |
| Màn hình tối | "lỗi phần cứng, cần đo điện áp, swap cáp FFC" | Chưa có bằng chứng nào cho lỗi phần cứng. Bản chạy được trên cùng board cho thấy phần cứng hoạt động |

Ba giả thuyết "đo điện áp / swap cáp FFC / cần tấm nền thứ hai" đều dựa trên
kết luận "panel JD9365" sai, nên không còn giá trị.

Một điểm đã kiểm chứng: bản chạy được đặt `EXAMPLE_PIN_NUM_BK_LIGHT = -1`, tức
firmware **không** điều khiển đèn nền qua GPIO. Đèn nền không phải biến số ở đây.

## 4. Đã làm

- Xoá `components/esp_lcd_jd9365_10_1/` (driver tự viết, không có trong registry).
- Dựng lại project theo `D:\Esp32_Project\mipi_dsi`: driver `espressif/esp_lcd_st7701`
  v1.1.5 + `init_cmds` của tấm nền, `disp_sleep`/`disp_on_off`, LVGL 9.2.2 RGB888.
- Build ra `esp32-p4-chatbot.bin` **565 824 B**, khớp từng byte với
  `mipi_dsi_panel.bin` — panel sáng, chứng minh phần cứng + cấu hình DSI đúng.
- Thay demo bằng UI EEZ Studio (`ui/src/ui/` + `main/chatbot_ui.c`), xoá
  `main/lvgl_demo_ui.c` (code chết — không có trong CMakeLists, không được gọi).
- Bản build hiện tại **612 320 B**, đã nạp lên board, màn hình hiển thị đúng.

## 5. Cạm bẫy môi trường đã gặp (ghi lại để không lặp)

Build thứ hai trong phiên fail với `cc1.exe: error: unknown cpu 'esp32p4' for
'-mtune'`. Nguyên nhân: extension ESP-IDF tự ghi
`firmware/esp32-p4-chatbot/.vscode/settings.json` trỏ
`idf.currentSetup` sang **v6.2-beta1**, rồi reconfigure build dir bằng bản đó.
Cờ `-mtune=esp32p4` chỉ có trong v6.2, không có trong 5.5.3.

Xác nhận nhanh:

```powershell
Select-String -Path firmware\esp32-p4-chatbot\build\compile_commands.json -Pattern "v6\.2-beta1"
```

Có kết quả ⇒ xoá `build/`, build lại. Chi tiết: `firmware/esp32-p4-chatbot/MODULE.md`.

## 6. Việc LLM trên P4

Xem `.work/research-p4-llm-deep.md`. Tóm tắt phần dùng được ngay:

- Trần tham số dense Q4 với 32 MB PSRAM: **~28–35M** (điểm ngọt 15–25M).
- **Không có** model chat tiếng Việt dựng sẵn nào < 30 MB.
- Đường đi: port `llama2.c` + PIE, train model 15–25M với tokenizer tiếng Việt
  4–6K token. ~3 tuần cho bản Hybrid (LLM → JSON intent → template).
- Chân SD đã xác minh từ BSP hãng và **đã mount thành công trên board thật**:
  `D0..D3 = GPIO39..42`, `CMD = 44`, `CLK = 43`, LDO channel 4, Slot 0.
