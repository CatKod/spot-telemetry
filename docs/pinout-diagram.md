# Sơ Đồ Nối Dây & Pinout Phần Cứng (`spot-telemetry`) — Bản 4 MCU (STM32H7 + 3 ESP32)

Tài liệu này mô tả sơ đồ đấu nối, phân chân cho **4 MCU** (`STM32H723ZGT6`, `ESP32-S3 N16R8`, `ESP32-CAM`, `Guition JC-ESP32P4-M3-DEV`) và toàn bộ thông số kỹ thuật đã khảo sát cho 2 màn hình, ESP-NOW, Ethernet OTA và IC mở rộng `SN74HC595N`.

> **Lưu ý trước khi cắm dây:**
>
> 1. **Chung Mass (Common GND):** Bắt buộc nối chung `GND` giữa cả 4 MCU, tất cả cảm biến, màn hình và bộ nguồn 5V ngoài.
> 2. **Tách nguồn Servo & ESP32-CAM:** Dùng nguồn **5V ngoài (tối thiểu 5V–3A)** cấp cho Servo thanh chắn (gắn thêm tụ `470–1000 µF` sát chân nguồn Servo) và chân `5V` của `ESP32-CAM`. Không lấy nguồn Servo từ chân 3.3V/5V trên board MCU để tránh sụt áp gây reset.
> 3. **Mức logic 3.3V:** Toàn bộ giao tiếp UART giữa 4 MCU và module RFID RC522 đều dùng **3.3V**.

---

## 1. Sơ đồ kết nối tổng thể (Power & Signal)

```mermaid
flowchart LR
    PWR5V["Nguồn ngoài 5V (3A+)"] -->|5V + GND + Tụ 1000uF| SERVO["Servo Thanh chắn"]
    PWR5V -->|5V + GND| CAM["ESP32-CAM AI-Thinker"]

    IR1["Bộ dò line 1 (5 IR: Ô 1-5)"] -->|5x Digital 3.3V| H7["STM32H723ZGT6"]
    IR2["Bộ dò line 2 (5 IR: Ô 6-10)"] -->|5x Digital 3.3V| H7
    RFID["RFID RC522 (3.3V SPI)"] <-->|SPI1| H7
    H7 -->|PWM 50Hz TIM3| SERVO
    H7 -->|SPI2| TFT["Màn 3.5 inch TFT ST7796U"]

    H7 <-->|"USART1 Header vàng ↔ UART0 (115200)"| S3["ESP32-S3 N16R8<br/>(MQTT Gateway)"]
    CAM <-->|"UART1 hoặc ESP-NOW"| S3
    P4["Guition JC-ESP32P4-M3-DEV<br/>(ESP32-P4 rev 1.0 + ESP32-C6)"] <-->|"UART2 (115200) / ESP-NOW"| S3
    P4 <-->|"MIPI-DSI 1-lane, FFC 15P"| MIPI["Màn 2.8 inch MIPI<br/>ST7701S + CST826"]
    P4 <-->|"Ethernet RJ45 (IP101)"| LAN["LAN / OTA Ethernet"]
```

---

## 2. Pinout chi tiết từng MCU

### 2.1. `STM32H723ZGT6` (LQFP144 — Gom chân theo đúng header vật lý của board)

*Đã gom chân sát nhau theo đúng sơ đồ header 2×30 trong `D:\STM32_my_lib\Sơ đồ STM32H723ZGT6\Sơ đồ chân.xlsx` (tránh hoàn toàn vùng QSPI `W25Q64` `PD11–PD13`, MicroSD `PC8–PC12/PD2`, USB `PA11/PA12`) và đồng bộ 100% với `firmware/stm32h7/stm32h7.ioc`.*

| Thiết bị / Ngoại vi | Vị trí trên Header Board | Ngoại vi STM32H7 | Chân (CubeMX) | Ghi chú |
| :--- | :--- | :--- | :--- | :--- |
| **RFID RC522 (3.3V)** | Cạnh trên, cụm `I–L` (4 cột liền) | `SPI1` (3 MHz) + 2 GPIO | `PA4`(`RFID_CS`), `PA5`(SCK), `PA6`(MISO), `PA7`(MOSI), `PB0`(`RFID_RST`) | Cắm 1 bó 5 dây liền nhau. Cấp **3.3V**. |
| **Màn 3.5" TFT — SPI (`ST7796U`)** | Cạnh trên, cụm `W–Z` (4 cột liền) | `SPI2` (12 MHz) + 4 GPIO | `PB13`(SCK), `PB15`(`SDI`/MOSI), `PB14`(`SDO`/MISO), `PB12`(`LCD_CS`), `PD8`(`LCD_RS`), `PD9`(`LCD_RST`), `PD10`(`LED`) | Đồng bộ tên chân & tốc độ Very High theo `Sơ đồ chân STM32.txt`. ⚠️ **`PD9` (`LCD_RST`) đã hỏng trên board hiện tại** — xem ghi chú dưới bảng. |

> ⚠️ **`PD9` (`LCD_RST`) hỏng — đã xác nhận bằng thực nghiệm (2026-12-14).**
>
> Triệu chứng khi `RST` không hoạt động: **đèn nền sáng đều, màn trắng xám, không hình** — kể cả khi init sequence đúng và MCU không fault (`CFSR = 0`). Lý do: panel không nhận được xung reset nên không bao giờ rời trạng thái POR, mọi lệnh `SWRESET`/`SLPOUT` sau đó đều vô nghĩa.
>
> Bài học chẩn đoán: **đèn nền sáng KHÔNG chứng minh `tft_init()` đã chạy** — `MX_GPIO_Init()` trong `gpio.c` đã kéo `LED_Pin` lên HIGH ngay từ đầu, trước cả `app_init()`.
>
> Nếu `PD9` vẫn hỏng: cần nối `LCD_RST` sang một GPIO dự phòng khác và sửa `LCD_RST_Pin`/`LCD_RST_GPIO_Port` trong `Core/Inc/main.h` + `.ioc`, rồi build lại. Bản thân driver **không** có đường phần mềm thay thế (`SWRESET` một mình là không đủ khi chân RST phần cứng bị kẹt ở mức thấp).
| **Màn 3.5" TFT — Cảm ứng CTP & SD** | Cạnh trên, cụm `T–V` (nằm sát ngay bên trái `SPI2`) | `I2C2` (400 kHz) + EXTI + 2 GPIO | `PB10`(`CTP_SCL`), `PB11`(`CTP_SDA`), `PE14`(`CTP_RST`), `PE15`(`CTP_INT` - EXTI15 Falling Pull-Up), `PE12`(`SD_CS`) | Toàn bộ 12 chân màn 3.5" nằm gọn trong 1 dải liên tiếp `T–Z`. |
| **Bộ dò line 1 (Ô 1–5)** | Cạnh dưới, **hàng ngoài (Hàng 5)**, cột `O–S` | 5× GPIO Input | `PG14`, `PG12`, `PG10`, `PD7`, `PD5` (`IR_SLOT_1..5`) | **Cắm nguyên 1 giắc Dupont 5-pin liền!** Cấp nguồn 3.3V. |
| **Bộ dò line 2 (Ô 6–10)** | Cạnh dưới, **hàng trong (Hàng 6)**, cột `O–S` | 5× GPIO Input | `PG15`, `PG13`, `PG11`, `PG9`, `PD6` (`IR_SLOT_6..10`) | **Cắm nguyên 1 giắc Dupont 5-pin liền!** |
| **Servo thanh chắn** | Cạnh dưới, cột `Z` (`Z5`) | `TIM3_CH1` (50 Hz) | `PC6` (`SERVO_PWM`) | Nguồn `5V` + `GND` lấy từ nguồn ngoài. |
| **UART ↔ `ESP32-S3`** | **Header vàng 5-pin có sẵn** (`TXD`/`RXD`/`GND`) hoặc Cạnh dưới cột `C` | `USART1` (115200) | `PA9`(TX), `PA10`(RX) | **Nối chéo:** Header `TXD` (`PA9`) → S3 `GPIO5` (RX), Header `RXD` (`PA10`) ← S3 `GPIO4` (TX). |
| **Debug SWD** | **Header vàng 4-pin SWD có sẵn** | `SYS` | `PA13`(SWDIO), `PA14`(SWCLK) | Nạp & debug qua ST-Link. |

---

### 2.2. `ESP32-S3` (`DevKitC-1 N16R8` — MQTT Gateway Trung Tâm)

* **Đặc điểm bản `N16R8` (Octal PSRAM):**
  * **Chân cấm tuyệt đối:** `GPIO26–37` (dùng cho Flash/PSRAM Octal) và strapping pins (`GPIO0`, `GPIO3`, `GPIO45`, `GPIO46`).
  * **Mẹo giải phóng cả 3 UART hardware:** Bật `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y` qua cổng USB-C (`GPIO19` / `GPIO20`) để nạp code & xem log. Khi đó `UART0`, `UART1`, `UART2` đều trống để nối tới 3 MCU còn lại.

| Kết nối | UART trên S3 | Chân `TX` (S3) | Chân `RX` (S3) | Nối tới chân đối diện |
| :--- | :--- | :--- | :--- | :--- |
| **S3 ↔ `STM32H7`** | `UART0` (remap) | `GPIO4` | `GPIO5` | `GPIO4` (TX) → STM32 `RXD` (`PA10`)<br>`GPIO5` (RX) ← STM32 `TXD` (`PA9`)<br>*(Chú ý: trên nhiều board S3, `GPIO43/44` được in là `TX/RX`; đổi sang `GPIO4/5` để cắm trực tiếp theo số chân)* |
| **S3 ↔ `ESP32-CAM`** *(nếu đi dây)* | `UART1` | `GPIO17` | `GPIO18` | `GPIO17` → CAM `GPIO15` (RX)<br>`GPIO18` ← CAM `GPIO14` (TX)<br>*(Hoặc bỏ dây nếu dùng ESP-NOW)* |
| **S3 ↔ `ESP32-P4`** | `UART2` | `GPIO8` | `GPIO9` | `GPIO8` → P4 `GPIO33` (RX)<br>`GPIO9` ← P4 `GPIO32` (TX) |

---

### 2.3. `ESP32-CAM` (AI-Thinker — Edge AI Biển số)

| Chức năng | Chân `ESP32-CAM` | Nối tới | Ghi chú quan trọng |
| :--- | :--- | :--- | :--- |
| **Nguồn cấp** | `5V`, `GND` | Nguồn ngoài `5V` | Nguồn yếu sẽ gây `Brownout` khi chụp ảnh / bật radio. |
| **Phương án A — Không dây (ESP-NOW)** | *(Không cần dây tín hiệu)* | Radio ↔ `ESP32-S3` | ESP-NOW native ổn định ở cả CAM và S3; chỉ cần cấp nguồn 5V cho CAM. |
| **Phương án B — Có dây (`UART1`)** | `GPIO14` (`TX`), `GPIO15` (`RX`) | `GPIO18` (`RX`), `GPIO17` (`TX`) của S3 | Điều kiện: không cắm thẻ SD. Giữ nguyên `GPIO1/GPIO3` để nạp code qua đế `ESP32-CAM-MB`. |
| **Đèn Flash có sẵn** | `GPIO4` | *(Tích hợp trên board)* | Có thể bật nhẹ khi chụp nếu thiếu sáng. |

> **Ghi chú nạp code `ESP32-CAM`:** Board này **không hỗ trợ auto-reset nạp tự động** qua USB (phải bấm thủ công nút `GPIO0`, `RST` trên đế nạp và `RST` trên chip đúng trình tự). Hiện tại `ESP32-CAM` đã được nạp sẵn firmware Wi-Fi OTA (`edge_ai/cam_stream_ota`), nên từ nay về sau **hãy nạp code qua Wi-Fi OTA** thay vì cắm dây nạp lại.

---

### 2.4. `ESP32-P4` — Guition **`JC-ESP32P4-M3-DEV`** (rev 1.0, ESP-IDF v5.5)

#### Tài nguyên tích hợp sẵn trên board (không đi dây, chỉ khai báo trong firmware)
| Khối | GPIO trên ESP32-P4 | Ghi chú |
| :--- | :--- | :--- |
| **ESP32-C6 Co-processor (SDIO / `esp_hosted`)** | `CLK=18`, `CMD=19`, `D0=14`, `D1=15`, `D2=16`, `D3=17`, `C6_RST=54` | Cấu hình trong `menuconfig` của `esp_hosted` + `esp_wifi_remote`. |
| **Ethernet IP101 (RMII 100Mbps)** | `MDC=31`, `MDIO=52`, `REF_CLK=50`, `PHY_PWR/RST=51` | Cắm cáp RJ45 vào router; hỗ trợ OTA qua Ethernet hoặc kết nối mạng ổn định. |
| **MIPI-DSI** | Cổng FFC 15P chuyên dụng | Xem chi tiết màn 2.8" ở mục 3.2. |

> *Lưu ý:* Các số GPIO onboard ở trên tổng hợp từ tài liệu cộng đồng (ESPHome / esp32.com). Đối chiếu lại với schematic/silkscreen của board Guition trên tay trước khi build driver.

#### Header mở rộng 2×13 & Kết nối UART ↔ `ESP32-S3`
Header 2×13 của board đưa ra các chân `GPIO1–5`, `GPIO20`, `GPIO32`, `GPIO33`, `GPIO45–47`, bus I2C và các chân `C6_U0RXD/TXD`, `C6_IO9`, `C6_CHIP_PU`. *(Lưu ý: `GPIO2–5` dùng chung JTAG nên cần gọi `gpio_config()` rõ ràng nếu dùng làm GPIO thường; tuyệt đối không dùng các chân `C6_*` cho ngoại vi khác).*

| Tín hiệu | GPIO P4 đề xuất | Nối tới `ESP32-S3` | Ghi chú |
| :--- | :--- | :--- | :--- |
| `UART1_TX` | `GPIO32` *(dự phòng: `GPIO46`)* | `GPIO9` (RX của S3) | Kiểm tra lại silkscreen header 2×13 trên board thật trước khi cắm. |
| `UART1_RX` | `GPIO33` *(dự phòng: `GPIO47`)* | `GPIO8` (TX của S3) | Nối chéo TX ↔ RX. |
| `GND` | GND header | GND chung | Bắt buộc. |

---

## 3. Thông số kỹ thuật 2 Màn hình (đã đọc từ `D:\Thiết Bị Ngoại Vi`)

### 3.1. Màn hình 3.5" TFT SPI (gắn với `STM32H7`)
- **IC điều khiển:** `ST7796U` *(file ghi chú cũ ghi `ST9776U`)* — giao tiếp **SPI 4-wire**, `COLMOD = 0x55` (RGB565 16-bit), `MADCTL = 0x48` (`MX | BGR`), tốc độ SPI an toàn **20–35 MHz** (`CPOL=Low`, `CPHA=1 Edge`, MSB First).
- **Cảm ứng điện dung (CTP, tùy chọn nếu cần dùng trên STM32H7):** Giao tiếp I2C Fast Mode `400 kHz` (`CTP_SDA`, `CTP_SCL`), kèm `CTP_RST` (GPIO Output High) và `CTP_INT` (EXTI Falling Edge, Pull-Up).
- **Lưu ý bus SPI:**
  - Nếu không dùng khe thẻ SD trên lưng màn hình, **kéo `SD_CS` lên 3.3V qua điện trở `10kΩ`** để thẻ SD không chiếm bus.
  - Chân `SDO(MISO)` của nhiều module TFT 3.5" không tự thả nổi (tri-state), vì vậy chỉ nên để riêng trên `SPI2` (như đang thiết kế trên STM32H7) hoặc bỏ trống nếu dùng chung bus với thiết bị SPI khác.

### 3.2. Màn hình 2.8" MIPI DSI (gắn với `JC-ESP32P4-M3-DEV`)
- **Model:** `WLK2802MIPI-15P-V2` — **2.8 inch** (không phải 2.7"), độ phân giải **480 × 640 IPS** (286 PPI).
- **IC hiển thị:** `ST7701S`, **MIPI 1-Lane** *(quan trọng: khi khởi tạo driver trên ESP-IDF v5.5 bắt buộc đặt `num_data_lanes = 1`, dù cổng DSI trên board P4 có 2 lane)*.
- **IC cảm ứng:** `CST826`, giao tiếp I2C (đi chung trên cáp FFC 15P, hỗ trợ cảm ứng trên ESP32-P4).
- **Cáp FFC:** Bắt buộc dùng cáp **FFC 15-pin, bước 1.0 mm, loại cùng chiều (同向)**. Tài liệu nhà sản xuất xác nhận tương thích trực tiếp với `JC-ESP32P4-M3-DEV`.

---

## 4. Ghi chú nghiên cứu bổ sung (ESP-NOW, Ethernet OTA, `SN74HC595N`)

### 4.1. Cân nhắc ESP-NOW giữa 3 con ESP32
- **`ESP32-CAM ⇄ ESP32-S3`:** Khả thi và ổn định (ESP-NOW native ở cả 2 chip). Giúp `ESP32-CAM` bỏ hẳn dây UART, chỉ cần cấp nguồn 5V.
  - *Lưu ý khi S3 vừa dùng Wi-Fi MQTT vừa dùng ESP-NOW:* ESP-NOW bắt buộc chạy cùng kênh Wi-Fi với Router/AP mà `ESP32-S3` kết nối (nên đặt Router cố định 1 kênh 2.4 GHz, ví dụ kênh 1 hoặc 6, để `ESP32-CAM` không bị lạc kênh).
- **`ESP32-S3 ⇄ ESP32-P4`:** ESP32-P4 không có radio nội, muốn dùng ESP-NOW phải đi qua `ESP32-C6` bằng `esp_hosted` + `esp_wifi_remote` (SDIO) — vẫn phụ thuộc phiên bản firmware C6. Do đó **giữ dây UART2 (`GPIO8/9` ↔ `GPIO32/33`)** làm kênh giao tiếp chính/dự phòng cho chắc chắn.

### 4.2. Tận dụng cổng Ethernet trên `JC-ESP32P4-M3-DEV` để nạp code (OTA)
- Vì board `JC-ESP32P4-M3-DEV` có sẵn **Ethernet IP101 (RJ45)**, có thể dùng **HTTP(S) OTA qua Ethernet (`esp_https_ota`)** để cập nhật firmware cho `ESP32-P4` (cần partition table có `ota_0` + `ota_1` và bật `CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE`).
- Nếu sau này muốn đẩy OTA cho `ESP32-S3` và `ESP32-CAM` mà không cần cắm USB: P4 tải file `.bin` qua Ethernet rồi chuyển sang S3 qua UART (921600 bps) và sang CAM qua ESP-NOW OTA (`espressif/esp-now`).

### 4.3. Mở rộng chân bằng `SN74HC595N` (Tùy chọn cho LED ô đỗ / còi)
- **`SN74HC595N` là IC dịch SIPO — chỉ mở rộng được chân OUTPUT**, không đọc được cảm biến (nếu cần mở rộng chân INPUT phải dùng **`74HC165`**).
- Có thể nối chuỗi **2 con `74HC595`** (chỉ tốn 3 chân GPIO: `SER/DATA`, `SRCLK`, `RCLK/LATCH`) vào `STM32H7` hoặc `ESP32-S3` để điều khiển **10 LED báo trạng thái từng ô đỗ + còi Buzzer + đèn cổng Xanh/Đỏ**:
  - Cấp `VCC = 3.3V` (+ tụ `100 nF` mỗi IC), `SRCLR(10) = 3.3V`, `OE(13) = GND`, nối tầng `QH'(9)` của IC1 → `SER(14)` của IC2.
  - Dùng điện trở hạn dòng `330Ω–1kΩ` cho mỗi LED (tổng dòng mỗi IC 595 không vượt ~70 mA).

---

## 5. Checklist kiểm tra phần cứng trước khi đóng điện

- [ ] Đo thông mạch: không chạm chập giữa `5V`, `3.3V` và `GND`.
- [ ] Tất cả các cặp **UART đều nối chéo** (`TX` ↔ `RX`) và có chung `GND`.
- [ ] Module RFID RC522 được cấp **3.3V** (không cắm nhầm 5V).
- [ ] Servo thanh chắn dùng **nguồn 5V ngoài** (có tụ lọc) và không rút nguồn từ MCU.
- [ ] Cáp FFC 15P của màn 2.8" MIPI là loại **cùng chiều**, cắm đúng mặt tiếp xúc vào `JC-ESP32P4-M3-DEV`.
- [ ] Chân `SD_CS` trên màn 3.5" TFT đã kéo lên 3.3V (nếu không dùng thẻ SD).
