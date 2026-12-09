# Chẩn đoán màn hình ESP32-P4 — 2026-12-09

## Tóm tắt một dòng

Panel thật là **JD9365 10.1" 800×1280**, không phải ST7701S 480×640 như tài
liệu cũ ghi. Đã sửa firmware cho khớp, nhưng **màn hình vẫn tối** vì chip đèn
nền `0x45` không trả lời trên bus I2C — nhiều khả năng là vấn đề phần cứng.

## Bằng chứng đã thu được (không suy đoán)

### 1. Panel nào?

| Nguồn | Nói gì |
| :--- | :--- |
| `1-Demo/ARDUINO-DEMO/jc_esp32p4_m3_lvgl_v8/pins_config.h` | `LCD_H_RES 800`, `LCD_V_RES 1280` |
| `.../src/lcd/esp_lcd_jd9365_10_1.c` | driver **JD9365**, 400+ dòng bảng lệnh init |
| Toàn bộ thư mục hãng | **không có một chữ "ST7701" nào** |
| `2-Specification/*.pdf` | "Maximum support 800*1280" |
| `main/boards/guition-jc-esp32p4-m3-dev/config.h` (xiaozhi) | `LCD_H_RES 800`, `LCD_V_RES 1280`, `LCD_BIT_PER_PIXEL 16` |

Kết luận: **JD9365, 800×1280, RGB565, 2 lane.**

### 2. Firmware cũ sai gì

`port_display.c` trước đây cấu hình ST7701S 480×640 RGB888, **1 lane 500 Mbps,
DPI 16 MHz**. Bốn thông số sai cùng lúc → không có tín hiệu nào khớp panel.

### 3. Đã sửa và xác minh

Build xanh, nạp lên board, log sạch:

```
I (2001) p4_display: MIPI PHY da co nguon (LDO3 @ 2500 mV)
I (2002) p4_display: buoc 0/5: bus I2C1 san sang (SDA=7 SCL=8)
I (2009) p4_display: I2C1 thay thiet bi 0x18 (ES8311 audio)
I (2016) p4_display: I2C1 thay thiet bi 0x38
I (2025) p4_display: I2C1: 2 thiet bi
I (3170) jd9365: LCD ID: FF FF FF
I (3312) p4_display: buoc 4/5: den nen do driver JD9365 bat (I2C1 @ 0x45)
I (3314) p4_display: buoc 5/5: man hinh san sang: 800x1280 RGB565, 2 lane @ 1500 Mbps, DPI 80 MHz
I (3322) ui_p4: giao dien san sang (800x1280)
I (3440) p4_display: task LVGL da chay
```

Không còn task watchdog. SD card mount thật: **256 GB, 4-bit, 40 MHz**.

### 4. Vì sao vẫn tối

Hai dấu hiệu độc lập, cùng chỉ về phần cứng:

| Dấu hiệu | Ý nghĩa |
| :--- | :--- |
| `I2C1: 2 thiet bi` chỉ có **0x18** và **0x38**, **không có 0x45** | Chip đèn nền không đáp lời. Không có đèn nền thì panel nhận DSI đúng đến đâu vẫn đen. |
| `jd9365: LCD ID: FF FF FF` | Panel không trả về ID qua DBI. Đọc được `0xFF` thường là đường dữ liệu bị kéo cao, không phải có chip trả lời. |

Hãng dùng đúng `0x45` / thanh ghi `0x96`
(`esp32p4-m3-dev.cc`, class `CustomBacklight`) — nên địa chỉ của tôi không sai.

Người dùng xác nhận: màn hình **hoàn toàn tối**, cáp FFC **đã cắm chặt**.

## Cần làm tại bàn (không thể làm từ xa)

1. **Đo điện áp trên connector FFC** khi board đang chạy: phải có ~3.3 V ở chân
   VCC và ~2.5 V ở VDD_MIPI_DPHY. Không có thì panel không được cấp nguồn.
2. **Đo chân SDA(GPIO7) / SCL(GPIO8)** bằng scope hoặc logic analyzer: nếu có
   xung nhưng không ai ACK thì chip chết hoặc không có trên tấm nền này.
3. **Thử swap chiều cáp FFC** nếu connector không chống ngược — một số panel
   15-pin đảo chiều tiếp điểm. Sai chiều cho đúng kết quả này: không ID, không
   đèn nền, bus I2C không thấy thiết bị.
4. **Đối chiếu mã tấm nền in trên cáp** (ví dụ `101M-8001280-IPS-CT-K` vs
   `10.1-DSI-TOUCH-A`). Hai bản này khác thanh ghi đèn nền (`0x86` vs `0x96`)
   nhưng cùng địa chỉ `0x45`.
5. Nếu có tấm nền thứ hai: cắm thử để tách "panel hỏng" khỏi "board hỏng".

## Đã commit

- `9fd7715` — sửa panel JD9365 + port_sd + I2C scan + UART console
- `7eaceb1` — bộ tool chẩn đoán (camera, serial, dispatch agy)

## Việc LLM trên P4

Xem `.work/research-p4-llm-deep.md`. Tóm tắt phần dùng được ngay:

- Trần tham số dense Q4 với 32 MB PSRAM: **~28–35M** (điểm ngọt 15–25M).
- **Không có** model chat tiếng Việt dựng sẵn nào < 30 MB.
- Đường đi: port `llama2.c` + PIE, train model 15–25M với tokenizer tiếng Việt
  4–6K token. ~3 tuần cho bản Hybrid (LLM → JSON intent → template).
- Chân SD đã xác minh từ BSP hãng và **đã mount thành công trên board thật**:
  `D0..D3 = GPIO39..42`, `CMD = 44`, `CLK = 43`, LDO channel 4, Slot 0.
