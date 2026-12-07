# Sơ Đồ Nối Dây & Đề Xuất Pinout Phần Cứng (`spot-telemetry`)

Tài liệu này đề xuất sơ đồ đấu nối và phân chân cho **4 MCU** (`STM32H7`, `ESP32-S3`, `ESP32-CAM`, `ESP32-P4`) cùng toàn bộ cảm biến, cơ cấu chấp hành và màn hình trên mô hình sa bàn 10 chỗ đỗ.

> **Lưu ý trước khi cắm dây:**
>
> 1. **Chung Mass (Common GND):** Bắt buộc nối chung `GND` giữa cả 4 MCU, tất cả cảm biến, màn hình và bộ nguồn 5V ngoài.
> 2. **Tách nguồn Servo & ESP32-CAM:** Dùng nguồn **5V ngoài (tối thiểu 5V–2A/3A)** cấp cho Servo thanh chắn, Relay và chân `5V` của `ESP32-CAM`. Không lấy nguồn Servo từ chân 3.3V/5V trên board STM32 hay ESP32 để tránh sụt áp gây reset MCU.
> 3. **Mức logic 3.3V:** Tất cả giao tiếp UART giữa 4 MCU và module RFID RC522 đều dùng **3.3V**. Riêng cảm biến siêu âm `HC-SR04` (5V) cần qua cầu phân áp (`1kΩ` + `2kΩ`) ở chân `ECHO` trước khi đưa vào `STM32H7`.

---

## 1. Sơ đồ kết nối tổng thể (Power & Signal)

```mermaid
flowchart LR
    PWR5V["Nguồn ngoài 5V (2A-3A)"] -->|5V + GND| SERVO["Servo Thanh chắn"]
    PWR5V -->|5V + GND| CAM["ESP32-CAM"]
    PWR5V -->|5V + GND| US["Siêu âm HC-SR04"]
    PWR5V -->|5V + GND| RELAY["Relay (Tùy chọn)"]

    IR1["Bộ dò line 1 (5 IR: Ô 1-5)"] -->|5x Digital 3.3V| H7["STM32H7"]
    IR2["Bộ dò line 2 (5 IR: Ô 6-10)"] -->|5x Digital 3.3V| H7
    US -->|TRIG + ECHO phân áp| H7
    RFID["RFID RC522 (3.3V SPI)"] <-->|SPI1| H7
    H7 -->|PWM 50Hz| SERVO
    H7 -->|GPIO| RELAY
    H7 -->|SPI2| TFT["Màn hình 3.5" TFT"]

    H7 <-->|"UART (115200, TX↔RX)"| S3["ESP32-S3 (Gateway)"]
    CAM <-->|"UART1 (115200, TX↔RX)"| S3
    P4["ESP32-P4 (rev 1.0)"] <-->|"UART2 (115200, TX↔RX)"| S3
    P4 <-->|MIPI-DSI Ribbon| MIPI["Màn hình 2.7" MIPI"]
```

---

## 2. Pinout chi tiết từng MCU

### 2.1. `STM32H7` (Trung tâm I/O & Hiển thị cổng)

*Lưu ý: Tùy theo board STM32H7 bạn dùng (Nucleo-H743ZI, WeAct H743VIT6, H750VBT6...), hãy kiểm tra lại trong STM32CubeMX để đảm bảo chân không bị trùng ngoại vi board có sẵn (LED/Button/USB).*

| Thiết bị / Ngoại vi         | Chân trên Module                   | Ngoại vi STM32H7 đề xuất       | Chân gợi ý (CubeMX)                                                                    | Ghi chú                                                                     |
| :-------------------------- | :--------------------------------- | :----------------------------- | :------------------------------------------------------------------------------------- | :-------------------------------------------------------------------------- |
| **Bộ dò line 1 (Ô 1–5)**    | `OUT1..OUT5`                       | GPIO Input (Pull-Up/No-Pull)   | `PE0`, `PE1`, `PE2`, `PE3`, `PE4`                                                      | Cấp nguồn `3.3V` cho board dò line để ra logic 3.3V an toàn.                |
| **Bộ dò line 2 (Ô 6–10)**   | `OUT1..OUT5`                       | GPIO Input (Pull-Up/No-Pull)   | `PE5`, `PE6`, `PE7`, `PE8`, `PE9`                                                      | Nối liên tiếp trên Port E để đọc nhanh.                                     |
| **Siêu âm (HC-SR04)**       | `TRIG` / `ECHO`                    | GPIO Out / Timer Input Capture | `PA0` (`TRIG`), `PA1` (`TIM2_CH2` - `ECHO`)                                            | `ECHO` qua cầu phân áp 5V → 3.3V.                                           |
| **RFID RC522 (3.3V)**       | `SCK, MISO, MOSI, SDA(CS), RST`    | `SPI1` + 2 GPIO                | `PA5`(SCK), `PA6`(MISO), `PA7`(MOSI), `PA4`(CS), `PB0`(RST)                            | Tuyệt đối cấp **3.3V**, không cấp 5V.                                       |
| **Servo thanh chắn**        | `PWM (Signal)`                     | `TIM3_CH1` (50Hz)              | `PB4` (hoặc `PC6`)                                                                     | Nguồn `5V` + `GND` lấy từ nguồn ngoài.                                      |
| **Relay (Tùy chọn)**        | `IN`                               | GPIO Output                    | `PB1`                                                                                  | Điều khiển đèn trợ sáng cho CAM hoặc còi.                                   |
| **Màn hình 3.5" TFT (SPI)** | `SCK, MOSI, MISO, CS, DC, RST, BL` | `SPI2` + 4 GPIO                | `PB13`(SCK), `PB15`(MOSI), `PB14`(MISO), `PB12`(CS), `PD8`(DC), `PD9`(RST), `PD10`(BL) | Dùng giao tiếp SPI để tiết kiệm chân.                                       |
| **UART ↔** `ESP32-S3`       | `TX` / `RX`                        | `USART3` (115200)              | `PB10`(TX), `PB11`(RX)                                                                 | **Nối chéo:** STM32 `TX` (`PB10`) → S3 `RX`, STM32 `RX` (`PB11`) ← S3 `TX`. |

---

### 2.2. `ESP32-S3` (MQTT Gateway Trung Tâm — 3 cổng UART)

*Mẹo tối ưu cho ESP32-S3:* Bật **USB Serial/JTAG Console** qua cổng USB-C (`GPIO19` / `GPIO20`) trong `idf.py menuconfig` (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`) để debug & nạp code. Khi đó **cả 3 UART phần cứng (**`UART0`**,** `UART1`**,** `UART2`**) đều hoàn toàn rảnh** để nối tới 3 MCU còn lại!

> **Cảnh báo chân cấm trên ESP32-S3:** Tránh dùng `GPIO26..GPIO37` (thường dùng cho Flash/PSRAM Octal trên bản N8R8/N16R8) và tránh strapping pins (`GPIO0`, `GPIO3`, `GPIO45`, `GPIO46`) cho đường UART.

| Kết nối              | UART trên S3    | Chân `TX` (S3) | Chân `RX` (S3) | Nối tới chân đối diện                                         |
| :------------------- | :-------------- | :------------- | :------------- | :------------------------------------------------------------ |
| **S3 ↔** `STM32H7`   | `UART0` (remap) | `GPIO43`       | `GPIO44`       | `GPIO43` → STM32 `RX` (`PB11`) `GPIO44` ← STM32 `TX` (`PB10`) |
| **S3 ↔** `ESP32-CAM` | `UART1`         | `GPIO17`       | `GPIO18`       | `GPIO17` → CAM `RX` `GPIO18` ← CAM `TX`                       |
| **S3 ↔** `ESP32-P4`  | `UART2`         | `GPIO8`        | `GPIO9`        | `GPIO8` → P4 `RX` `GPIO9` ← P4 `TX`                           |

---

### 2.3. `ESP32-CAM` (Edge AI Biển số)

Board `ESP32-CAM (AI-Thinker)` có hầu hết chân đã nối với cảm biến camera và khe thẻ SD.

| Chức năng                                        | Chân `ESP32-CAM`                              | Nối tới                                 | Ghi chú quan trọng                                                                       |
| :----------------------------------------------- | :-------------------------------------------- | :-------------------------------------- | :--------------------------------------------------------------------------------------- |
| **Nguồn cấp**                                    | `5V`, `GND`                                   | Nguồn ngoài `5V`                        | Không dùng chân `3.3V` để cấp nguồn chính; nguồn yếu sẽ gây lỗi `Brownout` khi chụp ảnh. |
| **UART ↔** `ESP32-S3` **(Cách 1 — Khuyên dùng)** | `GPIO14` (`TX`), `GPIO15` (`RX`) dùng `UART1` | `GPIO18` (`RX`), `GPIO17` (`TX`) của S3 | **Điều kiện:** Không cắm thẻ nhớ SD. Giữ nguyên `GPIO1/GPIO3` để nạp code & xem log.     |
| **UART ↔** `ESP32-S3` **(Cách 2 — Dự phòng)**    | `GPIO1` (`U0TXD`), `GPIO3` (`U0RXD`)          | `GPIO18` (`RX`), `GPIO17` (`TX`) của S3 | Chỉ cắm dây sang S3 **sau khi đã nạp firmware xong** (nếu không sẽ kẹt nạp code).        |
| **Đèn Flash có sẵn**                             | `GPIO4`                                       | *(Tích hợp trên board)*                 | Có thể bật nhẹ khi chụp nếu thiếu sáng (hoặc dùng Relay ngoài).                          |

---

### 2.4. `ESP32-P4` (rev 1.0 — Embedded Chatbot + Màn 2.7" MIPI)

*Lưu ý toolchain:* Dùng **ESP-IDF v5.5**.

| Chức năng                | Giao diện / Chân ESP32-P4                                               | Nối tới                               | Ghi chú                                                                                               |
| :----------------------- | :---------------------------------------------------------------------- | :------------------------------------ | :---------------------------------------------------------------------------------------------------- |
| **Màn hình 2.7" MIPI**   | Cổng **MIPI-DSI** (FPC/Header chuyên dụng trên board)                   | Cáp ribbon của màn 2.7" MIPI          | Cắm đúng chiều cáp ribbon theo datasheet board (không câu dây tay các lane MIPI).                     |
| **Debug / Nạp** `cactus` | Cổng USB-UART / USB-JTAG (`UART0`)                                      | PC                                    | Giữ nguyên để nạp model (~28–50MB) vào Flash/PSRAM và theo dõi log.                                   |
| **UART ↔** `ESP32-S3`    | `UART1` (gán chân GPIO trống trên header, VD: `GPIO37` TX, `GPIO38` RX) | `GPIO9` (`RX`), `GPIO8` (`TX`) của S3 | Kiểm tra sơ đồ header của đúng board P4 bạn đang cầm để chọn 2 chân GPIO không trùng I2C cảm ứng/LCD. |

---

## 3. Checklist kiểm tra phần cứng trước khi đóng điện

- [x] Đã đo thông mạch kiểm tra **không chạm chập** giữa `5V`, `3.3V` và `GND`.
- [x] Tất cả các cặp **UART đều nối chéo** (`TX` bên này vào `RX` bên kia) và có chung `GND`.
- [x] Chân `ECHO` của siêu âm HC-SR04 đã qua **cầu phân áp** xuống ~3.3V trước khi vào `STM32H7`.
- [x] Module RFID RC522 được cấp **3.3V** (không cắm nhầm 5V).
- [x] Servo thanh chắn dùng **nguồn 5V riêng** (không rút nguồn từ MCU).
