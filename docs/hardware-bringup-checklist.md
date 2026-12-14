# Checklist Bring-Up Phần Cứng (`spot-telemetry`)

Tài liệu này dùng cho kỹ sư phần cứng khi nhận board thật của 4 node (`STM32H7`, `ESP32-S3`, `ESP32-CAM`, `ESP32-P4`). Mọi mục kiểm tra đều bám theo `contracts/` và `docs/pinout-diagram.md`; không bổ sung linh kiện mới, không thay đổi sơ đồ nối dây hay số chân đã chốt.

> **Nguyên tắc chung trước khi cấp nguồn:**
> 1. Chỉ cấp nguồn cho từng board độc lập trước khi ghép dây UART liên mạch.
> 2. Đảm bảo nối chung `GND` giữa 4 MCU, cảm biến, màn hình và nguồn `5V` ngoài.
> 3. Mọi giao tiếp UART liên mạch dùng mức logic `3.3V`, tốc độ `115200 bps`, khung `8N1`, định dạng NDJSON kết thúc bằng `\n` (LF, không dùng `\r\n`) theo `contracts/uart-protocol/README.md`.
> 4. Kiểm tra contract toàn repo trước khi bắt đầu phiên bring-up:
>
> ```bash
> pnpm contracts:check
> ```

---

## 1. Node `STM32H7` (`firmware/stm32h7`)

Vai trò: trung tâm I/O thời gian thực (10 kênh IR, `RFID RC522`, Servo thanh chắn, màn hình `3.5" TFT`), giao tiếp `ESP32-S3` qua `USART1` (`PA9`/`PA10`). Không kết nối Wi-Fi/MQTT trực tiếp.

### 1.1. Nguồn cấp & kiểm tra điện áp

- [ ] Đo thông mạch bằng đồng hồ VOM giữa `5V`, `3.3V` và `GND` trên mạch `STM32H7` và các ngoại vi: không ngắn mạch (điện trở không về `0 Ω`).
- [ ] Đo điện áp cấp cho `RFID RC522`: đúng `3.3V ± 5%` (tuyệt đối không cấp `5V`).
- [ ] Đo điện áp nguồn ngoài cấp cho Servo thanh chắn: đúng `5V ± 5%` (nguồn ngoài 2A–3A), đã nối chung `GND` với `STM32H7`.

### 1.1b. Servo thanh chắn — kết quả chẩn đoán 2026-12-14

Triệu chứng ban đầu: servo chỉ **kêu tách tách nhỏ, trục không quay**, dù tháo rời
không tải và đã cấp nguồn 5V ngoài + nối chung GND. Servo **quay bình thường khi
test bằng Arduino**.

Đã loại trừ bằng phép đo thật với ST-Link (`mode=hotplug -r32`):

| Nghi vấn | Phép đo | Kết quả | Kết luận |
| :--- | :--- | :--- | :--- |
| Timer không chạy | `TIM3->CR1`, `CCER` | `0x1`, `0x1` | loại trừ |
| Sai tần số | `PSC=191`, `ARR=19999`, HCLK đo qua `SysTick->LOAD=191999` | 192 MHz / 192 = 1 µs, 19999 µs = **50 Hz** | loại trừ |
| Sai giá trị xung | quét `CCR1` 500→2500 µs | không mức nào làm servo quay | loại trừ |
| Chân không xuất xung | `GPIOC->IDR` bit6, `GPIOA->IDR` bit15 | đều toggle `1`/`0` theo duty | loại trừ |
| Chân PC6 hỏng | thêm kênh song song `TIM2_CH1`/`PA15` (chân đã chạy servo ở dự án SmartHome cũ) | PC6 và PA15 hành xử **y hệt nhau** | loại trừ |
| Thiếu dòng | cấp nguồn ngoài 5V riêng + chung GND | vẫn tách tách | loại trừ |

**Nguyên nhân thật: kẹt cơ khí trong hộp bánh răng servo.**
Sau khi tháo ra xoay nhẹ trục bằng tay, servo chạy lại bình thường
(2026-12-14 17:16, `CCR1` chuyển `0x7D0` = 2000 µs = vị trí MỞ và trục quay thật).

### 1.1c. Hiệu chuẩn góc servo (đo 2026-12-14)

Sau khi servo chạy lại, đo trực tiếp bằng cách ghi `CCR1` qua SWD:

| Xung | Góc thực tế |
| :--- | :--- |
| `1000 µs` | `30°` |
| `2000 µs` | `150°` |

→ **Servo này là loại hành trình 120°, không phải 180°.** Độ dốc
`120° / 1000 µs = 0.12 °/µs` (`≈ 8 µs mỗi độ`).

Hệ quả: thang đo `0..150°` cần dải xung `750..2000 µs` — `0°` **nằm ngoài** dải
`1000–2000 µs` hay dùng, nhưng vẫn trong dải phần cứng hiểu được (`500..2500 µs`).
Firmware vì thế kiểm tra theo dải phần cứng, không theo dải đo được.

**Vị trí thanh chắn chốt như sau:**

| Vị trí | Góc | Xung | `CCR1` |
| :--- | :--- | :--- | :--- |
| ĐÓNG | `0°` | `750 µs` | `0x2EE` |
| MỞ | `90°` | `1500 µs` | `0x5DC` |

`0°` = `1000 − 30×8.333 = 750 µs`; `90°` = `1000 + 60×8.333 = 1500 µs`. Cả hai đều
nằm trong dải `500..2500 µs` mà servo tiêu chuẩn hiểu là lệnh.

Vì sao MỞ `90°` chứ không phải `150°`: `150°` cần `2000 µs`, sát mép đo được;
sai số cơ khí + sai số duty IC đẩy vượt mép là kẹt lại. `90°` còn cách `500 µs`,
và đã đủ mở thanh chắn.

**Cách chỉnh góc** — sửa đúng một con số trong `firmware/stm32h7/Core/Inc/servo.h`:

```c
#define SERVO_ANGLE_CLOSED_DEG 0    /* ĐÓNG */
#define SERVO_ANGLE_OPEN_DEG   90   /* MỞ   */
```

Xung tự suy ra qua `SERVO_PULSE_FOR_ANGLE()`; `#error` chặn ngay lúc biên dịch nếu
xung rơi ra ngoài dải phần cứng `500..2500 µs`. `servo_set_angle()` kẹp vào **hợp**
của dải đo được (`30..150`) và hai vị trí ĐÓNG/MỞ — hiện là `0..150`, nên lệnh
"về `0°`" không bị âm thầm đẩy thành `30°`. Muốn chạy thử một góc bất kỳ:
`servo_set_angle(45);`.

Kiểm tra số học không cần board: `node tools/test-firmware.mjs` có suite
`stm32h7_servo_calibration`, chặn cả bốn giá trị `1000/2000` (hai mốc đo) và
`750/1500` (hai vị trí làm việc).

**Bài học cho lần sau — thứ tự chẩn đoán servo (từ rẻ đến đắt):**

1. **Nghe tiếng.** Có tiếng máy chạy → PWM đã tới, lỗi ở cơ khí hoặc nguồn.
   Im lặng → lỗi ở dây tín hiệu, chân, hoặc firmware chưa bật PWM.
2. **Xoay trục bằng tay khi mất điện.** Kẹt cứng / gợn tay → hộp bánh răng hỏng.
3. **Đo `CCR1` qua SWD** để biết firmware đặt xung gì (xem `tools/servo-sweep.py`).
4. **Đo `GPIOx->IDR`** để biết xung có thực sự ra chân hay không.

**Ghi chú firmware:** `firmware/stm32h7/Core/Src/tim.c` xuất cùng một xung ra
**cả hai** chân `PC6` (`TIM3_CH1`) và `PA15` (`TIM2_CH1`). PA15 là chân đã chứng
minh chạy servo thật trên board này (dự án SmartHome cũ, `GPIO_AF1_TIM2`), nên nếu
PC6 hỏng thì chỉ cần cắm dây tín hiệu sang PA15 — không phải sửa code.

**Công cụ:** `python tools/servo-sweep.py` kích servo trực tiếp qua SWD, bỏ qua
firmware đang chạy — dùng để tách bạch lỗi firmware với lỗi phần cứng.

### 1.2. Build & Flash firmware

- [ ] Kiểm tra toolchain ARM GCC, CMake, Ninja đã cài trên máy:
  ```bash
  arm-none-eabi-gcc --version
  cmake --version
  ninja --version
  ```
- [ ] Cấu hình và biên dịch firmware bằng preset có sẵn trong `firmware/stm32h7/CMakePresets.json`:
  ```bash
  cd firmware/stm32h7
  cmake --preset Debug
  cmake --build --preset Debug
  ```
  Kỳ vọng: sinh file nhị phân `.elf`/`.bin` trong `firmware/stm32h7/build/Debug/` với mã thoát `0`.
- [ ] Nạp firmware lên board qua ST-LINK (`[GIẢ ĐỊNH — cần xác minh]` tùy công cụ nạp cài trên máy và tên file `.elf` đầu ra):
  ```bash
  STM32_Programmer_CLI -c port=SWD -w build/Debug/stm32h7.elf -v -rst
  ```
  Kỳ vọng: bước verify (`-v`) báo thành công, MCU reset và khởi động bình thường.

### 1.3. Cấu hình UART (`115200 bps`, `8N1`)

- [ ] Nối bộ chuyển USB-UART `3.3V` vào `USART1` của `STM32H7` (`PA9` = `TX`, `PA10` = `RX`) (`TX`/`RX` nối chéo, chung `GND` theo `docs/pinout-diagram.md`) và mở cổng nối tiếp (`[GIẢ ĐỊNH — cần xác minh]` thay `COMx` hoặc `/dev/ttyUSB0` theo máy):
  ```bash
  python -m serial.tools.miniterm COMx 115200 --parity N --eol LF
  ```
- [ ] Che từng mắt IR từ ô 1 đến ô 10: quan sát trên serial xuất đúng frame JSON một dòng kết thúc bằng `\n`, khớp `contracts/uart-protocol/h7-to-s3.schema.json`:
  ```json
  {"type":"slots","mask":"1010011000","free":6}
  ```
  Xác nhận độ dài `mask` đúng 10 ký tự `[01]`, và `free` bằng đúng số ký tự `'0'` trong `mask`.
- [ ] Quẹt thẻ mẫu (`A1B2C3D4`, `B2C3D4E5`, hoặc thẻ Master `DEADBEEF`): quan sát nhận `{"type":"rfid","uid":"...","dir":"IN"}` (hoặc `"OUT"`), `uid` là chuỗi hex 4–16 ký tự.
- [ ] Gửi lệnh điều khiển từ PC xuống `STM32H7` qua serial theo `contracts/uart-protocol/s3-to-h7.schema.json`:
  ```json
  {"type":"cmd","servo":"OPEN","tft_msg":"WELCOME 51A-12345","tft_color":"GREEN","hold_ms":5000,"cmd_id":"cmd_0001"}
  ```
  Kỳ vọng: Servo quay mở thanh chắn trong `hold_ms` (mặc định 5000 ms) rồi tự đóng lại, màn hình `3.5" TFT` hiển thị đúng thông điệp và màu `GREEN`.

### 1.4. Kết nối MQTT

- [ ] Xác nhận kiến trúc: `STM32H7` **không** có Wi-Fi và **không** kết nối MQTT trực tiếp; mọi dữ liệu phải đi qua `USART1` sang `ESP32-S3`.

### 1.5. Heartbeat

- [ ] Quan sát cổng `USART1` trong ít nhất 30 giây: `STM32H7` gửi định kỳ mỗi 10–15 giây frame đúng `contracts/uart-protocol/h7-to-s3.schema.json`:
  ```json
  {"type":"heartbeat","uptime_sec":3600,"err":null}
  ```
- [ ] Gửi phản hồi `{"type":"heartbeat_ack","uptime_sec":3600}\n` (theo `contracts/uart-protocol/s3-to-h7.schema.json`) và xác nhận `STM32H7` không ghi lỗi mất kết nối `ESP32-S3`.

---

## 2. Node `ESP32-S3` (`firmware/esp32-s3-gateway`)

Vai trò: MQTT Gateway trung tâm duy nhất của tầng phần cứng; nối 3 đường UART tới `STM32H7`, `ESP32-CAM`, `ESP32-P4` và nối Wi-Fi tới MQTT Server.

### 2.1. Nguồn cấp

- [ ] Đo điện áp cấp cho board `ESP32-S3` qua USB-C hoặc chân nguồn: ổn định `5V` (đầu vào) và `3.3V` (chân 3V3 trên board), không reset do sụt áp khi bật Wi-Fi phát sóng.
- [ ] Kiểm tra chung `GND` giữa `ESP32-S3` với `STM32H7`, `ESP32-CAM`, `ESP32-P4`.

### 2.2. Build & Flash firmware

- [ ] Kiểm tra môi trường ESP-IDF (`v5.5` hoặc `v6.0` theo `firmware/esp32-s3-gateway/MODULE.md`):
  ```bash
  idf.py --version
  ```
- [ ] Nạp cấu hình Wi-Fi và MQTT từ biến môi trường / build flags (không hardcode mật khẩu vào mã nguồn), sau đó biên dịch và nạp (`[GIẢ ĐỊNH — cần xác minh]` vì project ESP-IDF chưa khởi tạo đầy đủ trong `firmware/esp32-s3-gateway/`):
  ```bash
  cd firmware/esp32-s3-gateway
  idf.py set-target esp32s3
  idf.py build
  idf.py -p COMx flash monitor
  ```
  Kỳ vọng: biên dịch thành công, nạp xong không báo lỗi boot loop hay `Brownout detector was triggered`.

### 2.3. Cấu hình UART (`115200 bps`, `8N1`)

- [ ] Kiểm tra cấu hình console debug dùng USB Serial/JTAG (`CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y` theo `docs/pinout-diagram.md`) để giải phóng cả 3 UART phần cứng.
- [ ] Kiểm tra độc lập từng cổng UART ở `115200 bps`, `8N1`, kết thúc `\n` bằng USB-UART `3.3V` hoặc `tools/uart-mock`:
  - Nhánh `STM32H7` ↔ `ESP32-S3`: nhận đúng `slots`, `rfid`, `heartbeat` và gửi đúng `cmd`, `heartbeat_ack`.
  - Nhánh `ESP32-S3` ↔ `ESP32-CAM`: phát đúng `capture` (1 lần cho mỗi lượt quẹt thẻ `rfid`) và nhận đúng `ocr_result` / `ocr_error`.
  - Nhánh `ESP32-S3` ↔ `ESP32-P4`: phát đúng `ctx` khi trạng thái ô đỗ thay đổi và trả đúng `tool_res` khi nhận `tool_req`.

### 2.4. Kết nối MQTT

- [ ] Kiểm tra `ESP32-S3` kết nối thành công tới broker MQTT cấu hình trong `MQTT_HOST`:`MQTT_PORT` với `MQTT_USER`/`MQTT_PASS` và tiền tố `MQTT_TOPIC_PREFIX` (mặc định `spot-telemetry`).
- [ ] Dùng client MQTT theo dõi toàn bộ nhánh topic (`[GIẢ ĐỊNH — cần xác minh]` yêu cầu đã cài `mosquitto-clients`):
  ```bash
  mosquitto_sub -h "$MQTT_HOST" -p "$MQTT_PORT" -u "$MQTT_USER" -P "$MQTT_PASS" -t "spot-telemetry/#" -v
  ```
  Kỳ vọng: nhận được gói tin trên `spot-telemetry/slots/state`, `spot-telemetry/devices/heartbeat`, và `spot-telemetry/gate/event` khi kích hoạt sự kiện cổng.
- [ ] Bắn lệnh test xuống `spot-telemetry/gate/command` (`[GIẢ ĐỊNH — cần xác minh]` yêu cầu `mosquitto_pub`):
  ```bash
  mosquitto_pub -h "$MQTT_HOST" -p "$MQTT_PORT" -u "$MQTT_USER" -P "$MQTT_PASS" -q 1 \
    -t "spot-telemetry/gate/command" \
    -m '{"command_id":"cmd_bringup_01","action":"OPEN_SERVO","session_id":null,"issued_by":"bringup-check","ts":1702000000}'
  ```
  Kỳ vọng: `ESP32-S3` nhận lệnh và chuyển tiếp frame `{"type":"cmd","servo":"OPEN",...,"cmd_id":"cmd_bringup_01"}` xuống `STM32H7`.

### 2.5. Heartbeat

- [ ] Theo dõi topic `{prefix}/devices/heartbeat` trong 45 giây:
  - Chu kỳ publish: `10–15 giây`.
  - `gateway_rssi` nằm trong khoảng `[-120, 0]` (dBm).
  - Trường `nodes` có đủ đúng 4 key: `esp32-s3`, `stm32h7`, `esp32-cam`, `esp32-p4`.
  - Khi rút nguồn tạm một node con (ví dụ `STM32H7`), sau thời gian timeout node đó chuyển `online: false` và ghi nhận `last_error` phù hợp.

---

## 3. Node `ESP32-CAM` (`firmware/esp32-cam`)

Vai trò: nhận lệnh `capture` qua UART từ `ESP32-S3`, chụp ảnh biển số, thực hiện OCR tại biên và trả `ocr_result` hoặc `ocr_error`. Không tự kết nối MQTT trực tiếp.

### 3.1. Nguồn cấp

- [ ] Cấp nguồn `5V` ngoài ổn định (tối thiểu 2A–3A) vào chân `5V` và `GND` của `ESP32-CAM` (không dùng chân `3.3V` làm nguồn chính theo `docs/pinout-diagram.md`).
- [ ] Đo điện áp tại chân `5V` của `ESP32-CAM` ngay lúc bật đèn Flash và chụp ảnh: không sụt dưới `4.75V` và log serial không xuất hiện cảnh báo `Brownout detector was triggered`.

### 3.2. Build & Flash firmware

> **Ghi chú phần cứng thực tế:** `ESP32-CAM` này **không thể nạp tự động** qua USB (phải bấm thủ công nút `GPIO0`, `RST` trên đế nạp và `RST` trên chip theo đúng trình tự). Hiện `ESP32-CAM` đã có sẵn firmware Wi-Fi OTA, nên từ nay về sau **hãy nạp code qua OTA** khi cập nhật firmware mới.

- [ ] Kiểm tra ESP-IDF (`v5.5` hoặc `v6.0` theo `firmware/esp32-cam/MODULE.md`):
  ```bash
  idf.py --version
  ```
- [ ] Biên dịch và nạp firmware qua mạch nạp `ESP32-CAM-MB` (USB-UART qua `GPIO1`/`GPIO3`; project ESP-IDF đã khởi tạo đầy đủ trong `firmware/esp32-cam/`):
  ```bash
  cd firmware/esp32-cam
  idf.py set-target esp32
  idf.py build
  idf.py -p COMx flash monitor
  ```
  Kỳ vọng: log `camera san sang (QVGA JPEG)` và dòng `frame buffer: PSRAM` hoặc `DRAM (khong co PSRAM)` khớp với board thật.
  Nạp xong phải **rút `GPIO0` khỏi GND** rồi reset để chạy app (không vào bootloader).
  Cũng phải đặt `Spot telemetry ESP32-CAM` → `CAM_ESPNOW_CHANNEL` bằng đúng kênh Wi-Fi mà `ESP32-S3` in ra lúc boot.

### 3.2b. Kiểm tra board một mình (chưa có `ESP32-S3`)

Node CAM bình thường chỉ chờ frame `capture` từ `ESP32-S3`, nên **khi chưa có
S3 nạp xong board sẽ im lặng** — không xem được ảnh, không phát hiện được
brownout. Chế độ bench (`CONFIG_CAM_BENCH_MODE`, bật mặc định) phát Wi-Fi AP
riêng để kiểm tra bằng điện thoại. Chi tiết: `docs/esp32-cam-bench-mode.md`.

- [ ] Nối Wi-Fi `spot-cam` / `spotcam123`, mở `http://192.168.4.1/`.
- [ ] Bấm **"Sức khoẻ"**, đọc `psram`:
  - `"present"` → board có PSRAM, chụp được VGA.
  - `"absent"` → đã kiểm tra, không có PSRAM, giữ QVGA.
  - `"unknown_disabled"` → build chưa bật `CONFIG_SPIRAM`, **chưa thể biết**.
    Bật rồi build lại trước khi kết luận.
- [ ] Chụp 20 lần không flash, rồi 20 lần có flash, đọc lại `/health`:
  `brownout_count` phải bằng `0`. Khác `0` → cần nguồn 5V riêng hoặc tụ
  `470 µF` gần chân `5V` (xem mục 3.1).
- [ ] Đặt biển số mẫu ở đúng **~45 cm** (khoảng cách đặt xe trước cổng khi quẹt thẻ),
  chụp và xem ảnh có phân biệt được ký tự không. **Ghi kết quả vào bảng cuối
  tài liệu** — đây là câu hỏi không thể trả lời bằng tài liệu.
- [ ] Nếu không đọc được: giảm `jpeg_quality` 12 → 8 trước, rồi mới đổi
  `FRAMESIZE_QVGA` → `FRAMESIZE_VGA` (chỉ khi `psram` = `present`).
- [ ] Kiểm tra xong thì **tắt `CONFIG_CAM_BENCH_MODE`** rồi build lại trước khi
  ghép vào hệ thống: bench và ESP-NOW dùng chung radio nên khi bench bật,
  ESP-NOW không được khởi tạo.

### 3.3. Cấu hình UART (`115200 bps`, `8N1`)

- [ ] Nối USB-UART `3.3V` vào cổng UART giao tiếp với `ESP32-S3` (theo `docs/pinout-diagram.md`, lưu ý tháo dây UART nếu dùng phương án dự phòng trùng chân nạp code).
- [ ] Mở terminal serial ở `115200 bps`, `8N1`, `LF` và gửi frame yêu cầu chụp theo `contracts/uart-protocol/s3-cam.schema.json`:
  ```json
  {"type":"capture","req_id":"req_001","flash":false}
  ```
- [ ] Đặt biển số mẫu trước ống kính và xác nhận phản hồi là đúng 1 dòng JSON kết thúc bằng `\n`:
  ```json
  {"type":"ocr_error","req_id":"req_001","error":"ocr_engine_unavailable","timeout":false}
  ```
  **Đây là kết quả ĐÚNG ở trạng thái hiện tại**: chưa có engine OCR (xem
  `firmware/esp32-cam/MODULE.md`), nên mọi `capture` trả `ocr_error` và
  `ESP32-S3` rơi vào nhánh fallback RFID.
  Kiểm tra:
  - `req_id` được echo **chính xác** bằng `"req_001"`.
  - `timeout` là `false` (không phải `ocr_timeout` — camera vẫn chụp được).
  - Khi nào tích hợp engine OCR thật thì kỳ vọng đổi thành `ocr_result` với
    `plate` đã bỏ khoảng trắng, độ dài `<= 16`, `conf` trong `[0, 1]`.
- [ ] Che ống kính / gây tối hoàn toàn rồi gửi `{"type":"capture","req_id":"req_002","flash":false}`: xác nhận vẫn trả `ocr_error` và echo đúng `req_id: "req_002"`.
- [ ] Gửi `{"type":"capture","req_id":"req_003","flash":true}`: xác nhận đèn Flash tích hợp (`GPIO4`) bật khi chụp rồi tắt sau khi hoàn tất.
- [ ] Gửi frame sai (`{"type":"capture"}` thiếu `req_id`) và xác nhận **không** có phản hồi — camera bỏ qua frame không hợp lệ thay vì echo id rác.

### 3.4. Kết nối MQTT

- [ ] Xác nhận kiến trúc: `ESP32-CAM` **không** mở kết nối MQTT độc lập; mọi dữ liệu OCR gửi về `ESP32-S3` qua UART1 để `ESP32-S3` tổng hợp vào `{prefix}/gate/event`.

### 3.5. Heartbeat

- [ ] Xác nhận trạng thái của `esp32-cam` trong `{prefix}/devices/heartbeat` (do `ESP32-S3` phát hành) báo `online: true` khi nối cáp UART bình thường, và chuyển `online: false` kèm `last_error` (ví dụ `uart timeout`) khi ngắt kết nối hoặc camera không phản hồi.

---

## 4. Node `ESP32-P4` (`firmware/esp32-p4-chatbot`)

Vai trò: chatbot ngoại tuyến kèm màn hình `2.8" MIPI-DSI`, nhận ngữ cảnh thực tế (`ctx`) và gọi truy vấn động (`tool_req`/`tool_res`) qua UART2 với `ESP32-S3`. Không gọi Supabase hay MQTT trực tiếp.

### 4.1. Nguồn cấp & màn hình MIPI

- [ ] Kiểm tra cáp ribbon màn hình `2.8" MIPI-DSI` đã cắm đúng chiều vào cổng MIPI-DSI trước khi cấp nguồn.
- [ ] Đo điện áp nguồn cấp cho board `ESP32-P4` ổn định, chung `GND` với `ESP32-S3`.
- [ ] Xác nhận màn hình `2.8" MIPI-DSI` sáng nền và hiển thị giao diện khởi động bình thường sau khi cấp nguồn.

### 4.2. Build & Flash firmware

- [ ] Kiểm tra đúng phiên bản **ESP-IDF v5.5** (bắt buộc cho `ESP32-P4` rev 1.0 theo `firmware/esp32-p4-chatbot/MODULE.md`; không dùng v6.0+):
  ```bash
  idf.py --version
  ```
  Kỳ vọng: chuỗi phiên bản bắt đầu bằng `ESP-IDF v5.5`.
- [ ] Biên dịch và nạp firmware (project ESP-IDF đã khởi tạo đầy đủ trong `firmware/esp32-p4-chatbot/`):
  ```bash
  cd firmware/esp32-p4-chatbot
  idf.py set-target esp32p4
  idf.py build
  idf.py -p COMx flash monitor
  ```
  Kỳ vọng đúng: `CONFIG_ESP32P4_REV_MIN_FULL=100` trong `sdkconfig` (rev 1.0).
  Nếu giá trị là `301`, firmware đã build cho rev 3.1 và **sẽ từ chối boot** trên
  board rev 1.0 — phải bật `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y` (đã có trong
  `sdkconfig.defaults`).
  Firmware hiện **không nạp tệp mô hình nào**: chatbot chạy bằng luật, không dùng
  LLM trên bo (xem `firmware/esp32-p4-chatbot/MODULE.md`).

### 4.3. Cấu hình UART (`115200 bps`, `8N1`)

- [ ] Nối USB-UART `3.3V` vào cổng UART giao tiếp với `ESP32-S3` ở `115200 bps`, `8N1`, `LF`.
- [ ] Gửi bản tin ngữ cảnh theo `contracts/uart-protocol/s3-p4.schema.json`:
  ```json
  {"type":"ctx","free":4,"occupied":[1,2,3,5,6,7],"gate":"CLOSED","ts":1702000000}
  ```
  Kỳ vọng: chatbot trên `ESP32-P4` phản hồi đúng số chỗ trống (`4`) và danh sách ô đang có xe mà không cần Internet.
- [ ] Kiểm tra luồng `tool_req` / `tool_res`: hỏi `xe cua toi 51A12345 dau roi` trên `ESP32-P4`, xác nhận `ESP32-P4` phát frame đúng `contracts/uart-protocol/s3-p4.schema.json`:
  ```json
  {"type":"tool_req","tool":"GET_SESSION","arg":"51A12345","req_id":"req_t0001"}
  ```
  Gửi lại:
  ```json
  {"type":"tool_res","req_id":"req_t0001","ok":true,"data":{"plate":"51A12345","slot_index":7}}
  ```
  Kỳ vọng: `ESP32-P4` in ra `Xe 51A12345 dang o vi tri so 7.` — `req_id` phải khớp
  đúng thì câu trả lời mới được nhận (frame lệch `req_id` bị bỏ qua, không treo).
  Nếu `ok:false` hoặc hết 2 s chờ, chatbot nói thật là chưa tra cứu được.
  *(Hiện `ESP32-S3` trả `ok:false` với `reason:"not_implemented"` cho `CHECK_CARD`
  và `GET_SESSION` vì S3 không gọi Supabase — xem `port_link_p4.c`.)*

### 4.4. Kết nối MQTT & Supabase

- [ ] Xác nhận quy tắc bắt buộc trong `contracts/uart-protocol/README.md`: `ESP32-P4` **không** gọi Supabase và **không** kết nối MQTT trực tiếp; mọi dữ liệu động đi qua `ESP32-S3` bằng `ctx` hoặc `tool_req`/`tool_res`.

### 4.5. Heartbeat

- [ ] Xác nhận trạng thái `esp32-p4` xuất hiện trong `{prefix}/devices/heartbeat` (do `ESP32-S3` phát hành) với `online: true` khi nối UART ổn định và chuyển `online: false` khi ngắt cáp UART.

---

## 5. Đối chiếu topic & payload MQTT giữa firmware thật và `tools/mqtt-simulator`

Cả firmware thật (`ESP32-S3`) và `tools/mqtt-simulator` đều phải tuân thủ tuyệt đối 4 JSON Schema trong `contracts/mqtt-topics/`. Firmware thật phải publish **payload có cấu trúc JSON giống hệt** simulator để `services/mqtt-bridge`, Web và Mobile hoạt động không cần nhánh rẽ đặc biệt.

### 5.1. Bảng đối chiếu 4 topic

| Topic | Chiều | QoS (Contract) | Retain (Contract) | Schema xác thực | Hành vi của `tools/mqtt-simulator` | Yêu cầu bắt buộc ở firmware thật (`ESP32-S3`) |
| :--- | :--- | :---: | :---: | :--- | :--- | :--- |
| `{prefix}/slots/state` | MCU → Server | `1` | `true` | `contracts/mqtt-topics/slots.schema.json` | Publish `{ ts, free_count, full, slots[10] }` (mỗi ô có `slot`, `occupied`, `locked`) khi khởi động và theo timer | Publish cấu trúc JSON giống hệt khi trạng thái 10 ô thay đổi; bắt buộc đủ đúng 10 phần tử `slot` `1..10`, `retain=true`, `QoS=1` |
| `{prefix}/gate/event` | MCU → Server | `1` | `false` | `contracts/mqtt-topics/gate-event.schema.json` | Publish `{ ts, direction, rfid_uid, plate, plate_confidence, action_taken, image_url, session_id }` qua `publishGateEvent()` | Publish cấu trúc JSON giống hệt mỗi lượt xe vào/ra; `rfid_uid` dùng `""` nếu không đọc được thẻ; `plate` dùng `null` nếu OCR thất bại; `action_taken` thuộc 4 enum `OPENED_AUTO`, `OPENED_ADMIN`, `DENIED_FULL`, `DENIED_MISMATCH`; `retain=false`, `QoS=1` |
| `{prefix}/gate/command` | Server → MCU | `1` | `false` | `contracts/mqtt-topics/gate-command.schema.json` | Subscribe với `QoS=1`, parse JSON `{ command_id, action, session_id, issued_by, ts }` và gọi callback `onCommand` | Subscribe cùng topic với `QoS=1`, xử lý đủ 3 action `OPEN_SERVO`, `CLOSE_SERVO`, `OVERRIDE_ALLOW`, chuyển thành frame `cmd` sang `STM32H7` kèm `cmd_id = command_id` |
| `{prefix}/devices/heartbeat` | MCU → Server | `0` | `true` | `contracts/mqtt-topics/heartbeat.schema.json` | Publish định kỳ (mặc định 10s) `{ ts, gateway_rssi, nodes: { "esp32-s3", "stm32h7", "esp32-cam", "esp32-p4" } }` | Publish định kỳ 10–15s cấu trúc JSON giống hệt; dùng đúng 4 key thuộc enum `device_node_id`; `retain=true`, `QoS=0` |

> **Lưu ý khi đối chiếu với simulator:** Trong `tools/mqtt-simulator/src/index.ts`, hàm `publish()` hiện gửi mặc định `{ qos: 1 }` cho cả 3 topic đầu ra. Khi đưa firmware thật lên chạy, ngoài việc khớp 100% JSON Schema, kỹ sư cần kiểm tra đúng cờ `QoS` và `Retain` theo bảng trên (nguồn chuẩn là `contracts/mqtt-topics/README.md`).

### 5.2. Quy trình kiểm chứng payload thật bằng công cụ

- [ ] Xác nhận schema gốc trong repo hợp lệ:
  ```bash
  pnpm contracts:validate
  ```
- [ ] Bắt ít nhất 1 mẫu payload thật của mỗi topic (`slots/state`, `gate/event`, `devices/heartbeat`) từ `ESP32-S3` trên broker (`[GIẢ ĐỊNH — cần xác minh]` dùng `mosquitto_sub`):
  ```bash
  mosquitto_sub -h "$MQTT_HOST" -p "$MQTT_PORT" -u "$MQTT_USER" -P "$MQTT_PASS" -t "spot-telemetry/slots/state" -C 1 > slots_real.json
  mosquitto_sub -h "$MQTT_HOST" -p "$MQTT_PORT" -u "$MQTT_USER" -P "$MQTT_PASS" -t "spot-telemetry/devices/heartbeat" -C 1 > heartbeat_real.json
  mosquitto_sub -h "$MQTT_HOST" -p "$MQTT_PORT" -u "$MQTT_USER" -P "$MQTT_PASS" -t "spot-telemetry/gate/event" -C 1 > gate_event_real.json
  ```
- [ ] Validate trực tiếp các file JSON vừa bắt được bằng Ajv có sẵn trong `node_modules` của repo (cùng phiên bản `ajv` + `ajv-formats` với `tools/validate-contracts.mjs`):
  ```bash
  node -e "import('node:fs').then(async ({readFileSync})=>{const {Ajv2020}=await import('ajv/dist/2020.js');const addFormats=(await import('ajv-formats')).default;for(const [s,f] of [['contracts/mqtt-topics/slots.schema.json','slots_real.json'],['contracts/mqtt-topics/heartbeat.schema.json','heartbeat_real.json'],['contracts/mqtt-topics/gate-event.schema.json','gate_event_real.json']]){const a=new Ajv2020({allErrors:true,strict:false});addFormats(a);const v=a.compile(JSON.parse(readFileSync(s,'utf8')));const ok=v(JSON.parse(readFileSync(f,'utf8')));console.log(f,ok?'PASS':v.errors);if(!ok)process.exit(1);}})"
  ```
  Kỳ vọng: cả 3 tệp in `PASS` và mã thoát `0` (không thừa trường vì mọi schema đều đặt `additionalProperties: false`).
- [ ] Chạy `services/mqtt-bridge` kết nối vào broker thật và xác minh dữ liệu ghi vào 5 bảng Supabase (`parking_slots`, `rfid_cards`, `parking_sessions`, `gate_events`, `device_status`) không phát sinh lỗi `upsert`/`insert`.

---

## 6. Đối chiếu UART NDJSON giữa firmware thật và `tools/uart-mock`

Trước khi đấu dây trực tiếp 4 MCU với nhau, kiểm chứng từng MCU thật với `tools/uart-mock` qua bộ chuyển USB-UART `3.3V` để chắc chắn định dạng NDJSON khớp 100% `contracts/uart-protocol/*.schema.json`.

### 6.1. Bảng đối chiếu 3 cặp UART

| Cặp UART | Tuyến vật lý | Schema áp dụng | Loại frame (`type`) cần kiểm chứng |
| :--- | :--- | :--- | :--- |
| `h7-s3` | `STM32H7` ↔ `ESP32-S3` (`UART3` của S3 ↔ `USART1` của H7) | `contracts/uart-protocol/h7-to-s3.schema.json`, `contracts/uart-protocol/s3-to-h7.schema.json` | H7→S3: `slots`, `rfid`, `heartbeat`; S3→H7: `cmd`, `heartbeat_ack` |
| `s3-cam` | `ESP32-S3` ↔ `ESP32-CAM` (`UART1`) | `contracts/uart-protocol/s3-cam.schema.json` | S3→CAM: `capture`; CAM→S3: `ocr_result`, `ocr_error` |
| `s3-p4` | `ESP32-S3` ↔ `ESP32-P4` (`UART2`) | `contracts/uart-protocol/s3-p4.schema.json` | S3→P4: `ctx`, `tool_res`; P4→S3: `tool_req` |

### 6.2. Mục kiểm chứng bắt buộc trên đường dây thật

- [ ] Chạy kịch bản tham chiếu bằng `tools/uart-mock` để xuất và kiểm tra luồng chuẩn đối chiếu:
  ```bash
  python tools/uart-mock/uart_mock.py --pair h7-s3 --scenario normal
  python tools/uart-mock/uart_mock.py --all-pairs --scenario camera_timeout
  ```
  Kỳ vọng: script in `[OK] Kich ban chay xong, tat ca frame hop le schema.` (xem thêm `tools/uart-mock/README.md`).
- [ ] Kiểm tra ký tự kết thúc dòng: bắt luồng byte thô từ UART thật và xác nhận mỗi frame kết thúc bằng `0x0A` (`\n`), **không** xuất hiện `0x0D 0x0A` (`\r\n`) và không có ký tự xuống dòng nằm giữa JSON.
- [ ] Kiểm tra trường bắt buộc `type`: mọi frame từ cả 4 MCU đều có `"type"` hợp lệ và không chứa trường lạ (`additionalProperties: false`).
- [ ] Kiểm tra quy tắc chống gọi lặp: với mỗi lượt quẹt thẻ `rfid`, `ESP32-S3` chỉ gửi **đúng 1 frame `capture`** (không spam `ESP32-CAM`).
- [ ] Kiểm tra 4 tình huống fallback theo `contracts/uart-protocol/README.md`:
  - [ ] **CAM timeout / `ocr_error`**: cổng vẫn mở bằng RFID, ghi nhận `plate_verified = false`, hiện cảnh báo trên Web Admin.
  - [ ] **Biển số lệch 1 ký tự (Levenshtein ≤ 1)**: hệ thống chấp nhận fuzzy match và tự động mở cổng.
  - [ ] **Biển số lệch nhiều ký tự**: cổng **không** tự động mở, hiển thị cảnh báo trên TFT + Web Admin, mở được khi Admin gửi `OVERRIDE_ALLOW` hoặc quẹt thẻ Master.
  - [ ] **Bãi đầy 10/10 (`mask: "1111111111"`, `free: 0`)**: từ chối mở cổng cho xe vào, ghi nhận `action_taken = DENIED_FULL`.
  - [ ] **Tự động đóng thanh chắn**: sau lệnh `OPEN`, `STM32H7` giữ barrier mở hết thời gian `hold_ms` rồi tự hạ xuống.

---

## 7. Nghiệm thu & Sign-off Bring-Up

Chỉ ký nghiệm thu khi toàn bộ các mục ở Mục 1–6 đã đạt hoặc có ghi chú sai khác được phê duyệt rõ ràng.

| Hạng mục | Đạt / Chưa đạt | Ghi chú sai khác (nếu có) | Họ tên người ký | Ngày ký (`YYYY-MM-DD`) |
| :--- | :---: | :--- | :--- | :--- |
| 1. Node `STM32H7` (nguồn, flash, USART1, heartbeat) | [ ] | | | |
| 2. Node `ESP32-S3` (nguồn, flash, 3 UART, MQTT, heartbeat) | [ ] | | | |
| 3. Node `ESP32-CAM` (nguồn 5V, flash, UART1, OCR) | [ ] | | | |
| 4. Node `ESP32-P4` (nguồn, IDF v5.5, MIPI 2.8", UART2) | [ ] | | | |
| 5. Đối chiếu MQTT thật vs `tools/mqtt-simulator` | [ ] | | | |
| 6. Đối chiếu UART NDJSON thật vs `tools/uart-mock` | [ ] | | | |
| **Nghiệm thu tổng thể sẵn sàng tích hợp End-to-End** | [ ] | | | |
