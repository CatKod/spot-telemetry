# Kế hoạch tích hợp phần cứng — Bước 4

Ngày lập: 2026-12-09 (đêm 2026-12-08)
Người lập: agent (chạy tự động, người dùng đã đi ngủ)

## 1. Điểm xuất phát

### 1.1. Phần cứng đã có

Theo `docs/pinout-diagram.md` (bản 4 MCU đã cập nhật theo header thật):

| Node | Trạng thái |
| :--- | :--- |
| `STM32H723ZGT6` | ✅ đã đấu: 2 bộ dò line (10 IR), RFID RC522, servo thanh chắn, màn 3.5" ST7796U + cảm ứng CST826, UART1 sang S3 |
| `ESP32-S3 N16R8` | ✅ đã đấu: 3 UART, Wi-Fi/MQTT |
| `ESP32-CAM` | ✅ nguồn 5V — **thiếu dây UART1 sang S3** |
| `ESP32-P4` (`JC-ESP32P4-M3-DEV`) | ✅ đã đấu: màn 2.8" MIPI `WLK2802MIPI-15P-V2`, UART2 sang S3, Ethernet |
| `HC-SR04` siêu âm | ❌ **chưa có** |

Hai thiếu hụt trên quyết định 2 lựa chọn kiến trúc ở mục 3.

### 1.2. Thay đổi trong `git diff` cần bám theo

Đã đọc và commit thành `91bd884` (firmware) + `388dd7c` (docs). Các điểm phải bám:

- UART ↔ S3 chuyển từ `USART3` (PB10/PB11) sang **`USART1` (PA9/PA10)** — dùng header vàng có sẵn trên board.
- IR slot đổi từ `PE0..PE9` sang: **PD5, PD6, PD7** (ô 5, 10, 4) và **PG9..PG15** (ô 9, 3, 8, 2, 7, 1, 6).
- TFT đổi tên `TFT_*` → `LCD_*`, thêm `LED` (backlight) ở PD10, tốc độ Very High.
- Thêm **I2C2** (PB10/PB11) cho cảm ứng CTP, `CTP_RST` PE14, `CTP_INT` PE15 (EXTI rising, pull-up), `SD_CS` PE12.
- `parking_core.c` + `uart_ndjson.c` bị **bỏ khỏi** `cmake/stm32cubemx/CMakeLists.txt` (file do CubeMX sinh). Phải thêm lại ở `CMakeLists.txt` cấp project, không sửa file generated.

### 1.3. Toolchain đã xác nhận chạy được

| Tool | Đường dẫn | Đã kiểm |
| :--- | :--- | :--- |
| ARM GCC 14.3.1 | `D:\ST\STM32CubeCLT_1.22.0\GNU-tools-for-STM32\bin` | ✅ build `stm32h7.elf` 35 620 B flash |
| ESP-IDF v5.5.3 | `D:\ProgramData\Espressif\frameworks\esp-idf-v5.5.3` | ✅ `idf.py --version` OK, `set-target esp32p4` OK |
| CMake / Ninja | `C:\Program Files\CMake`, winget ninja | ✅ |

> **Lưu ý:** `export.ps1` của ESP-IDF bị hỏng trên máy này — nó resolve Python 3.15
> thay vì venv `idf5.5_py3.11_env` đã cài. Đã viết `tools/idf-env.ps1` để pin
> đúng venv + toolchain, thay vì chạy lại `install.ps1` (tải lại ~2 GB).
> Dùng: `. .\tools\idf-env.ps1` rồi gọi `idf ...`.

## 2. Hai quyết định kiến trúc do thiếu phần cứng

### 2.1. `HC-SR04` chưa có → siêu âm phải "vắng mặt an toàn"

`ultrasonic.c` không được treo chương trình khi thiếu cảm biến:

- `TIM2_CH2` input capture bật, nhưng nếu quá `US_TIMEOUT_MS` (80 ms) không có
  cạnh lên → coi như `present = false`.
- Frame `gate_trigger` gửi `present:false` (đúng quy tắc 4 trong contract
  `uart-protocol/README.md`: mất ECHO → `present: false`).
- Cổng vẫn mở được bằng RFID khi siêu âm chết (fallback), chỉ mất chức năng
  chống kẹp (`hold_ms` về 0).

**Không** gate logic nào phụ thuộc cứng vào siêu âm.

### 2.2. Thiếu dây `CAM ↔ S3` → chuyển sang ESP-NOW

Pinout ghi rõ 2 phương án; phương án B (UART1) cần dây chưa có. Chọn:

- **Kênh chính: ESP-NOW** (không cần dây, chỉ cần chung kênh Wi-Fi).
- `port_link_cam.c` ở S3 giữ **cả hai** đường: ESP-NOW và UART1. Frame NDJSON
  giống hệt nhau, nên chỉ khác transport.
- Bật ESP-NOW sau khi Wi-Fi STA kết nối xong, lấy `channel` thực tế của AP và
  set cho `esp_now`. Nếu router đổi kênh, S3 bắt sự kiện và re-init.
- UART1 (`GPIO17/18`) vẫn khởi tạo — cắm dây là chạy ngay, không cần build lại.

## 3. Phạm vi công việc

Mỗi node cần đủ 3 lớp, đúng chủ trương "tách `core/` (logic) khỏi `port/` (I/O)"
đã đặt ở Bước 2:

```
core/   ← đã có từ Bước 2, KHÔNG sửa (đang có 284 test host)
port/   ← I/O thật: HAL / ESP-IDF
main    ← vòng lặp ứng dụng, nối core + port
```

### 3.1. `STM32H7` (ưu tiên 1 — phần cứng đã đấu đủ nhất)

| File mới | Nội dung |
| :--- | :--- |
| `port/slot_io.c` | Đọc 10 IR theo đúng mapping PD5/PD6/PD7 + PG9..PG15 → mask |
| `port/ultrasonic.c` | TIM2_CH2 IC non-blocking, timeout 80 ms |
| `port/rc522.c` | Driver SPI1 tối giản: init, REQA, anticollision → UID hex |
| `port/servo.c` | TIM3_CH1, 50 Hz, giữ góc theo `hold_ms` |
| `port/tft_st7796.c` | SPI2, init ST7796U, fill, text 5x7, khung 10 ô |
| `port/ctp_cst826.c` | I2C2 + EXTI15, đọc toạ độ chạm (dùng cho nút trên màn) |
| `port/uart_link.c` | USART1 + ring buffer TX/RX, NDJSON line framing, IRQ |
| `app.c` | Vòng lặp 10 ms: quét IR 100 ms, siêu âm, RFID, nhận `cmd`, vẽ TFT, heartbeat 10 s |

Sửa `main.c`: thay `while(1){}` bằng `app_init()` + `app_run()`.

Verify: `cmake --build --preset Debug` ra `.elf`; `arm-none-eabi-size` báo flash/RAM.

### 3.2. `ESP32-S3` (ưu tiên 2 — hub)

| File mới | Nội dung |
| :--- | :--- |
| `main/main.c` | `app_main`: NVS, Wi-Fi STA, MQTT, 3 UART, ESP-NOW, task loop |
| `main/port_link_h7.c` | UART0 (GPIO4/5) ↔ H7 |
| `main/port_link_cam.c` | ESP-NOW + UART1 (GPIO17/18) ↔ CAM |
| `main/port_link_p4.c` | UART2 (GPIO8/9) ↔ P4 |
| `main/port_mqtt.c` | `esp-mqtt`, publish slots/event/heartbeat, subscribe gate/command |
| `main/app_gateway.c` | Ghép `gateway_core` với I/O: quyết định, publish, điều phối CAM |

Sửa `main/CMakeLists.txt` + `sdkconfig.defaults` (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`).

Verify: `idf build` → `.bin`; `idf size`.

### 3.3. `ESP32-P4` (ưu tiên 3 — màn 2.8")

Bám `D:\Esp32_Project\mipi_dsi` (đã chạy thật):

- `num_data_lanes = 1`, `lane_bit_rate = 500 Mbps`, DPI clock **16 MHz**
- RGB888, `WLK2802MIPI-15P-V2` → **không** có PCA9536
- LDO chan 3 @ 2500 mV cho PHY
- LVGL 9.2.2, draw buffer ở PSRAM

| File | Nội dung | Trạng thái |
| :--- | :--- | :--- |
| `main/mipi_dsi_lcd_example_main.c` | DSI bus + ST7701S DBI/DPI + LVGL port (flush cb, tick) + `app_main`. | ✅ có |
| `ui/design.eez-project` + `ui/src/ui/*` | UI 3 màn: **Chat** / **Bãi đỗ** (10 ô) / **Cài đặt**, sinh bởi EEZ Studio. | ✅ có |
| `main/chatbot_ui.c/h` | Glue EEZ ↔ chatbot: bong bóng chat, bàn phím ảo, cập nhật ô đỗ từ `ctx`. | ✅ có |
| `main/port_link_s3.c` | UART2 (GPIO32/33) NDJSON. | ❌ chưa làm |
| `main/port_touch.c` | IC cảm ứng — **chưa xác định được IC và bản đồ chân I2C**. Không có `lv_indev` nào trong project. | ❌ chưa làm |
| `main/port_sd.c` | Thẻ MicroSD (chân đã xác minh: `D0..D3=GPIO39..42`, `CMD=44`, `CLK=43`, LDO4, slot 0). | ❌ chưa làm |

### 3.4. `ESP32-CAM` (ưu tiên 4)

| File mới | Nội dung |
| :--- | :--- |
| `main/port_camera.c` | `esp32-camera`, JPEG, capture |
| `main/port_ocr.c` | OCR biển số — **stub có cấu trúc**: trả `conf` theo heuristic vùng trắng; chỗ cắm model ESP-DL thật |
| `main/port_link_s3.c` | ESP-NOW (+ UART1 dự phòng) |
| `main/main.c` | Nhận `capture` → chụp → OCR → `ocr_result` / `ocr_error`, timeout |

> OCR thật cần model huấn luyện — ngoài phạm vi đêm nay. Ghi rõ trong báo cáo để
> lần sau cắm model vào đúng một hàm `ocr_recognize()`.

### 3.5. Màn hình LVGL — dùng eeZ Studio CLI

Yêu cầu: "dùng cli của eez studio để gen ra code lvgl".

**Đã xong.** Đường đi thực tế không dùng harness CLI:

- `tools/eez/gen-p4-chatbot-ui.js` sinh `ui/design.eez-project` (JSON, review
  được trong git; đổi kích thước / số ô đỗ là sửa một hằng số trong script).
- `EEZ Studio.exe --build-project ui/design.eez-project` sinh code C vào
  `ui/src/ui/`. Cài ở `C:\Users\kimvi\AppData\Local\Programs\eezstudio\`.
- Template `ui.c` lấy từ `tools/eez/build-templates.json`, đã vá để thêm
  `#include <string.h>` và `loadScreen(SCREEN_ID_CHAT)`.
- `main/chatbot_ui.c` là **lớp glue duy nhất sửa tay** — code trong
  `ui/src/ui/` là code sinh, không sửa.

Harness `D:\ProgramData\CLI-Anything\eez-studio\agent-harness` vẫn tồn tại
nhưng **không cần dùng**, vì `EEZ Studio.exe` có sẵn trên máy này build được
project trực tiếp.

## 4. Thứ tự thực hiện & cách kiểm

| Bước | Việc | Kiểm chứng |
| :--- | :--- | :--- |
| 1 | `tools/idf-env.ps1` + `.gitignore` build dir | `idf --version` |
| 2 | H7 `port/` + `app.c` + CMake | `cmake --build --preset Debug` → `.elf` |
| 3 | S3 gateway | `idf build` → `.bin` |
| 4 | P4 màn hình | `idf build` → `.bin` |
| 5 | CAM | `idf build` → `.bin` |
| 6 | `pnpm test:firmware` (284 test) vẫn xanh | script |
| 7 | `pnpm test` + `pnpm typecheck` không hồi quy | script |
| 8 | eeZ project + code C sinh bằng EEZ Studio | `node tools/eez/gen-p4-chatbot-ui.js` + `EEZ Studio.exe --build-project` |

## 5. Rủi ro đã biết

1. **Board P4 đã có và đã nạp được** — màn hình hiển thị đúng UI EEZ. Rủi ro
   "chỉ chứng minh ở mức biên dịch" **không còn áp dụng cho P4**. Ba firmware
   còn lại (H7, S3, CAM) vẫn chỉ verify ở mức build.
2. **`HAL_TIM_IC` với `Period = 0xFFFFFFFF`** — TIM2 là 32-bit nên OK, nhưng phải
   xử lý wrap khi tính delta.
3. **RC522 trên SPI1 3 MHz** — HAL SPI2 dùng `SPI_DATASIZE_4BIT` ở cả 2 kênh
   (CubeMX sinh mặc định); `SPI_DATASIZE_4BIT` = 4 **bit** thật, cần kiểm khi
   build — nếu sai phải sửa `.ioc` chứ không sửa tay trong `spi.c`.
4. **MIPI DSI lane** — pinout cảnh báo rõ `num_data_lanes = 1` dù cổng có 2 lane;
   làm sai là màn trắng.
5. **`GPIO26..37` trên S3 N16R8** là Flash/PSRAM Octal — không được cấp phát.
6. **`PE15` `CTP_INT` đang là EXTI rising trong khi pinout ghi falling** — giữ
   nguyên như `.ioc` (user đã chọn) và xử lý cả 2 cạnh trong driver.

## 6. Điều sẽ KHÔNG làm đêm nay

- Model OCR thật cho CAM (cần dataset + huấn luyện).
- Model `cactus` cho P4 (repo `D:\GitHub\cactus` có, nhưng nhúng model 28–50 MB
  cần partition + PSRAM tuning, và phải build thật mới biết).
- TLS cho MQTT (cần broker thật + cert).
- **Cảm ứng cho P4** — chưa xác định được IC và bản đồ chân I2C của tấm nền.
