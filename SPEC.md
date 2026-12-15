# SPEC Tổng Thể Hệ Thống Bãi Đỗ Xe Thông Minh (`spot-telemetry`)

> **Phiên bản:** 1.0 (Chốt kiến trúc & kế hoạch tích hợp toàn trình phục vụ nộp/bảo vệ đồ án)  
> **Cập nhật:** 2026-12-14  
> **Repository:** `https://github.com/CatKod/spot-telemetry.git` (branch `main`)

---

## 1. Tổng quan Kiến trúc Hệ thống

`spot-telemetry` là mô hình bãi đỗ xe thông minh **10 ô đỗ + 1 cổng ra/vào**, sử dụng **4 MCU** phân tách trách nhiệm rõ ràng, kết nối với **MQTT Broker riêng → `mqtt-bridge` → Supabase (PostgreSQL + Realtime)**, phục vụ **2 Web (User & Admin trên Vercel)**, **2 Mobile builds (Android APK & iOS IPA từ Expo)** và **1 MCP Server (Cloudflare Workers)**.

> **Quyết định phần cứng đã chốt (BẮT BUỘC tuân thủ):**
> - **Không dùng cảm biến siêu âm `HC-SR04`** và **không dùng Relay** (đã loại bỏ toàn bộ khỏi schema, firmware và docs ở commit `0952da7`). Luồng cổng đi trực tiếp: **RFID → ESP32-CAM OCR → Servo (`hold_ms`)**.
> - **Biển số demo in đen trắng (B&W)** trên giấy A4 → Edge AI OCR chạy đầu vào **1 kênh Grayscale (`128×32×1`)** + cơ chế **2-Pass Flash-Retry (`GPIO4`)** khi confidence `< 0.75`.
> - **Chỉ duy nhất `ESP32-S3`** kết nối MQTT Broker; 3 MCU còn lại giao tiếp với `ESP32-S3` qua UART NDJSON (riêng `ESP32-CAM ↔ ESP32-S3` hỗ trợ song song **ESP-NOW** và **UART1**).

```mermaid
flowchart TB
    subgraph FIELD["Tầng Phần Cứng (4 MCU)"]
        direction LR
        IR["10x Cảm biến IR<br/>(2 bộ dò line 5 IR)"] --> H7
        RFID["RFID RC522<br/>(SPI1 3.3V)"] <--> H7
        H7["STM32H723ZGT6<br/>(Real-time I/O)"] -->|TIM3_CH1 PWM 50Hz| SERVO["Servo Thanh chắn<br/>(Nguồn ngoài 5V 3A)"]
        H7 -->|SPI2 + I2C2| TFT["Màn 3.5&quot; TFT ST7796U"]

        H7 <-->|"USART1 (PA9/PA10)<br/>↔ UART0 (GPIO4/5) NDJSON"| S3["ESP32-S3 N16R8<br/>(Hub / MQTT Gateway)"]
        CAM["ESP32-CAM AI-Thinker<br/>(SpotLPR-V3 INT8 + Flash-Retry<br/>+ Wi-Fi OTA)"] <-->|"ESP-NOW (chính)<br/>hoặc UART1 (GPIO17/18)"| S3
        P4["ESP32-P4 rev 1.0<br/>(Guition JC-ESP32P4-M3-DEV)<br/>Needle2 LLM + MIPI 2.8&quot;"] <-->|"UART2 (GPIO8/9<br/>↔ GPIO32/33) NDJSON"| S3
    end

    subgraph CLOUD["Tầng Truyền Thông & Cloud"]
        S3 <-->|"MQTT 1883 / MQTTS 8883<br/>mqtt.toolhub.app"| MQTT["MQTT Broker"]
        MQTT <-->|"subscribe / publish"| BRIDGE["services/mqtt-bridge<br/>(Node.js / TypeScript)"]
        BRIDGE <-->|"Service Role Key"| SB["Supabase<br/>(PostgreSQL + Realtime)"]
        MCP["services/mcp-worker<br/>(Cloudflare Workers MCP)"] <-->|"REST + MQTT/CMD"| SB
        MCP -.->|"publish gate/command"| MQTT
    end

    subgraph CLIENT["Tầng Ứng Dụng (2 Web + 2 Mobile + AI)"]
        SB <-->|"Realtime"| WUSER["apps/web-user<br/>(Vercel)"]
        SB <-->|"Realtime"| WADMIN["apps/web-admin<br/>(Vercel)"]
        SB <-->|"Realtime"| MOB["apps/mobile<br/>(Expo Android APK + iOS IPA)"]
        WADMIN -->|"/api/gate-command"| MCP
        AI["AI Agent / MCP Client"] <-->|"MCP JSON-RPC"| MCP
    end
```

---

## 2. Danh mục 4 MCU & Pinout Chuẩn (`docs/pinout-diagram.md`)

| MCU | Vai trò | Toolchain / Ràng buộc | Pinout cốt lõi |
|---|---|---|---|
| **`STM32H723ZGT6`** | Đọc 10 IR, RFID RC522, PWM Servo, hiển thị TFT 3.5" | **CMake + ARM GCC 14.3.1** (`firmware/stm32h7/stm32h7.ioc`) | IR 1–5: `PG14,PG12,PG10,PD7,PD5`; IR 6–10: `PG15,PG13,PG11,PG9,PD6`; RFID SPI1: `PA4/5/6/7, PB0`; Servo TIM3_CH1: `PC6`; TFT SPI2: `PB12-15, PD8-10`; CTP I2C2: `PB10/11, PE14/15`; USART1 ↔ S3: `PA9(TX)/PA10(RX)`. |
| **`ESP32-S3 N16R8`** | Hub trung tâm, chạy `gateway_core`, kết nối Wi-Fi/MQTT | **ESP-IDF v5.5.3**, `CONFIG_ESP_CONSOLE_USB_SERIAL_JTAG=y`, cấm `GPIO26-37` | UART0 ↔ H7: `GPIO4(TX)/GPIO5(RX)`; UART1 ↔ CAM: `GPIO17(TX)/GPIO18(RX)` (+ **ESP-NOW**); UART2 ↔ P4: `GPIO8(TX)/GPIO9(RX)`. |
| **`ESP32-CAM`** (AI-Thinker, ESP32-D0WD-V3) | Edge AI OCR biển số **`SpotLPR-V3` INT8** + Flash-Retry + Wi-Fi OTA | **ESP-IDF v5.5.3**, `-O2`, pre-alloc `108 KB INTERNAL_DRAM`, Task Core 1. **KHÔNG auto-flash USB — CHỈ NẠP QUA WI-FI OTA (`http://spot-cam.local/ota`, hoặc `http://<ip>/ota` / SoftAP `http://192.168.4.1/ota`)** | OV2640 chuẩn AI-Thinker; Flash LED: `GPIO4`; PWDN power-cycle: `GPIO32`; UART1 ↔ S3: `GPIO14(TX)/GPIO15(RX)` (khi không cắm SD) hoặc **ESP-NOW**. |
| **`ESP32-P4`** (`Guition JC-ESP32P4-M3-DEV`) | Chatbot offline **Needle2** (9.1 tok/s) + màn 2.8" MIPI `ST7701S` (1-lane) | **ESP-IDF v5.5.3**, **BẮT BUỘC `rev 1.0`**: `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y`, `CONFIG_ESP32P4_REV_MIN_100=y` (360 MHz / PSRAM 200 MHz) + `ND_HAVE_PIE` (`__riscv_xesppie`) | MIPI-DSI 1-lane FFC 15P (`WLK2802MIPI-15P-V2`); UART ↔ S3: `GPIO32(TX)/GPIO33(RX)`; Ethernet IP101 onboard. |

---

## 3. Năm Luồng Dữ Liệu & Điều Khiển Toàn Trình (End-to-End Flows)

Toàn bộ schema nguồn chân lý nằm tại `contracts/` (kiểm tra bằng `pnpm contracts:check`).

### Luồng 1 — Trạng thái 10 ô đỗ xe (Real-time Telemetry)
1. `STM32H7` quét 10 chân IR mỗi `100 ms` + debounce → khi đổi mask, gửi NDJSON qua `USART1`:
   `{"type":"slots","mask":"1010011000","free":6}\n`
2. `STM32H7` đồng thời cập nhật lưới 10 ô lên màn hình **3.5" TFT**.
3. `ESP32-S3` nhận frame `slots` →
   - Publish MQTT (QoS 1, Retain `true`) tới `{prefix}/slots/state` (`slots` mảng đủ 10 phần tử, `free_count`, `ts`).
   - Đẩy context sang `ESP32-P4` qua `UART2`: `{"type":"ctx","free":6,"occupied":[1,3,6,7],"gate":"CLOSED","ts":...}\n`.
4. `services/mqtt-bridge` nhận `{prefix}/slots/state` → upsert bảng `parking_slots` trên **Supabase**.
5. Supabase Realtime phát tức thì tới **`apps/web-user`**, **`apps/web-admin`**, **`apps/mobile`**; `services/mcp-worker` (`get_parking_status`) đọc trực tiếp bảng này.

### Luồng 2 — Nghiệp vụ Cổng Ra/Vào (RFID + Edge AI OCR `SpotLPR-V3` + 2-Pass Flash-Retry + Servo)
1. Xe tới cổng → chủ xe quẹt thẻ RFID trên `RC522` (`STM32H7`).
2. `STM32H7` gửi `{"type":"rfid","uid":"A1B2C3D4","dir":"IN"}\n` sang `ESP32-S3`.
3. `ESP32-S3` kiểm tra:
   - Nếu là **thẻ Master** (`MASTER001`) → mở cổng ngay không cần chờ OCR.
   - Nếu bãi đầy (`free == 0` với `dir == "IN"`) → từ chối (`DENIED_FULL`), gửi `cmd` hiển thị cảnh báo đỏ lên TFT 3.5".
   - Bình thường → `ESP32-S3` gửi `{"type":"capture","req_id":"req_001","flash":false}\n` sang `ESP32-CAM` (qua ESP-NOW hoặc UART1).
4. `ESP32-CAM` chạy pipeline **2-Pass Adaptive OCR (`SpotLPR-V3` INT8, ~1.07s/pass trên Core 1, Arena 95.9 KB `INTERNAL_DRAM`)**:
   - **Pass 1 (Không Flash):** Giải mã JPEG → Stage 1 Weber-contrast ROI + tách/gộp biển 2 dòng (`W/H < 2.0`) thành dải `128×32×1` → Stage 2 `SpotLPR-V3` INT8 (4 op chuẩn) + Greedy CTC + hậu xử lý luật VN → `(plate_1, conf_1)`.
   - **Pass 2 (nếu `conf_1 < 0.75`):** Bật Flash `GPIO4` → chờ `150 ms` + bỏ 2 frame DMA cũ → chụp frame mới → **tắt ngay `GPIO4` (`< 400 ms` chống brownout)** → chạy lại Stage 1 + Stage 2 → chọn kết quả có `confidence` cao hơn.
   - Trả về `ESP32-S3`: `{"type":"ocr_result","req_id":"req_001","plate":"30M4253","conf":0.996}\n` (hoặc `ocr_error` nếu lỗi).
5. `ESP32-S3` đối khớp kết quả theo quy tắc fallback (`contracts/uart-protocol/README.md` mục 5):
   - Khớp chuẩn hoặc fuzzy (`Levenshtein <= 1`) → mở cổng tự động (`OPEN`), gửi `cmd` (`servo:"OPEN"`, `hold_ms:5000`, `tft_msg`, `tft_color:"GREEN"`) về `STM32H7`.
   - CAM timeout / `ocr_error` → fallback mở bằng RFID hợp lệ, gắn cờ `plate_verified=false`, gửi cảnh báo lên `web-admin`.
   - Sai biển số nặng / thẻ lạ → giữ cổng đóng, cảnh báo đỏ trên TFT + `web-admin` chờ Admin bấm Override hoặc quẹt thẻ Master.
6. `ESP32-S3` publish `{prefix}/gate/event` → `mqtt-bridge` ghi `gate_events` & mở/đóng `parking_sessions` trên Supabase → Realtime lên `web-admin` & `apps/mobile`.

### Luồng 3 — Điều khiển Thanh chắn từ xa (Web Admin & MCP Server)
1. Admin bấm **Mở/Đóng cổng** hoặc **Override duyệt tay** trên `apps/web-admin` (hoặc AI Agent gọi MCP tool `control_gate_servo`).
2. `apps/web-admin` gọi `/api/gate-command` → chuyển tiếp tới `services/mcp-worker` (`control_gate_servo`, kèm `ADMIN_TOKEN` nếu bật auth).
3. `mcp-worker` xác thực và đẩy lệnh tới `{prefix}/gate/command` (hoặc qua cơ chế command queue/bridge tới MQTT).
4. `ESP32-S3` nhận `{prefix}/gate/command` → phát frame `{"type":"cmd","servo":"OPEN","hold_ms":5000,...}\n` sang `STM32H7` → Servo `TIM3_CH1` mở thanh chắn và tự đóng sau `hold_ms`.

### Luồng 4 — Chatbot Nhúng Offline + Live Tool (`ESP32-P4`)
1. `ESP32-S3` định kỳ đẩy `{"type":"ctx","free":...,"occupied":[...],"gate":...}\n` sang `ESP32-P4` qua `UART2`.
2. Người dùng hỏi trên `ESP32-P4` (màn hình 2.8" MIPI hoặc UART console) → mô hình **Needle2** (`needle2.cact`, 13.7 MB, 9.1 tok/s) suy luận offline.
3. Khi cần dữ liệu động (ví dụ tra chỗ trống, tìm xe), `ESP32-P4` gửi `{"type":"tool_req","tool":"GET_SLOTS",...}\n` sang `ESP32-S3` và nhận lại `tool_res` (theo `docs/p4-chatbot-schema-v3-SPEC.md`). **P4 không gọi Supabase trực tiếp.**

### Luồng 5 — Giám sát Sức khỏe 4 MCU (Heartbeat) & Wi-Fi OTA
1. `STM32H7`, `ESP32-CAM`, `ESP32-P4` gửi `heartbeat` mỗi 10–15s về `ESP32-S3`.
2. `ESP32-S3` tổng hợp 4 node (`esp32-s3`, `stm32h7`, `esp32-cam`, `esp32-p4`) và publish `{prefix}/devices/heartbeat` (Retain `true`) → `mqtt-bridge` cập nhật bảng `device_status` → hiển thị Online/Offline trên `web-admin` và tool `get_device_health` của `mcp-worker`.
3. Cập nhật firmware `ESP32-CAM` luôn đi qua **Wi-Fi OTA (`POST http://<cam-ip>/ota`)**, kèm Debug Online `GET /health`, `GET /logs`, `GET /ocr`.

---

## 4. Trạng thái Hiện tại & Danh sách Việc Cần Tích Hợp (Integration Gaps)

| Thành phần | Trạng thái độc lập | Việc cần tích hợp khép kín để bảo vệ |
|---|---|---|
| `contracts/` + `packages/` | ✅ PASS `pnpm contracts:check`, `typecheck`, `test` | Giữ 100% tương thích schema khi nối các module |
| `firmware/stm32h7` | ✅ Build `.elf` sạch, đã bỏ HC-SR04, 325/325 unit test host PASS | Xác minh `app.c` + `port/uart_link.c` gửi đúng `slots`/`rfid`/`heartbeat` & nhận `cmd` mở Servo + vẽ TFT |
| `firmware/esp32-s3-gateway` | ✅ Có `gateway_core` + 3 UART + ESP-NOW + MQTT | Xác minh build `idf.py build` sạch, kiểm tra cấu hình Wi-Fi/MQTT từ env/sdkconfig, xác minh mapping ESP-NOW/UART1 tới `esp32-cam` và UART2 tới `esp32-p4` |
| `firmware/esp32-cam` vs `edge_ai/cam_stream_ota` | ✅ `edge_ai/cam_stream_ota` đã chạy thật `SpotLPR-V3` INT8 (`1.07s`, `95.9 KB INTERNAL_DRAM`, đọc `30M4253` 99.6%, `29A60225` 93.9%) + Flash-Retry + Wi-Fi OTA.<br>⚠️ `firmware/esp32-cam` vẫn là stub `cam_port_ocr.c` và chưa có Wi-Fi OTA! | **Ưu tiên #1:** Hợp nhất `ocr_engine.cpp` + `plate_preprocess.c` + `spotlpr_v3_clean_int8.tflite` + 2-Pass Flash-Retry + Wi-Fi OTA (`/ota`, `/health`, `/logs`, `/ocr`) vào `firmware/esp32-cam` (thay stub `cam_port_ocr.c`), giữ nguyên `cam_link` (ESP-NOW + UART1) theo `s3-cam.schema.json`. Build sạch `< 1.75 MB` để nạp qua OTA! |
| `firmware/esp32-p4-chatbot` & `esp32-p4-chatbot-2` | ✅ UI LVGL 2.8" chạy riêng; Needle2 LLM chạy thật 9.1 tok/s trên rev 1.0 | **Ưu tiên #2:** Bổ sung `port_link_s3.c` (UART2 `GPIO32/33` theo `s3-p4.schema.json`) để nhận `ctx` 10 ô đỗ và gửi `tool_req`/`tool_res` tới S3; nối tối thiểu luồng `ctx` + `tool_req` vào bản P4 chính, giữ nguyên ràng buộc `rev 1.0` + `ND_HAVE_PIE`. |
| `services/mqtt-bridge` | ✅ Đã code xong kết nối MQTT ↔ Supabase | **Ưu tiên #3:** Chạy kiểm thử end-to-end thật/mô phỏng (`mqtt-simulator` → `mqtt-bridge` → Supabase/mock) kiểm tra cả 4 topic `slots/state`, `gate/event`, `gate/command`, `devices/heartbeat`. |
| `services/mcp-worker` | ✅ 5 tools theo `contracts/mcp-tools/tools.json`, sẵn sàng Cloudflare Workers | Xác minh `control_gate_servo` thực sự nối thông với `mqtt-bridge`/Supabase/MQTT command flow và `apps/web-admin` `/api/gate-command`. |
| `apps/web-user` & `apps/web-admin` | ✅ Deploy `READY` trên Vercel (`spot-telemetry-user.vercel.app`, `spot-telemetry-admin.vercel.app`) | Kiểm tra end-to-end Realtime + nút điều khiển Servo/Override trên `web-admin` + build/typecheck xanh 100%. |
| `apps/mobile` | ✅ CI GitHub Actions build APK + iOS IPA (`mobile-v0.2.2`), đã sửa `EXPO_PUBLIC_SUPABASE_*` | Giữ `typecheck` & tests xanh; không phá cấu hình Expo env. |

---

## 5. Tiêu chí Nghiệm thu Trước Khi Bảo Vệ (Definition of Done)

1. `pnpm.cmd check` (`typecheck` + `test` + `contracts:check`), `pnpm.cmd test:firmware`, và `pnpm.cmd uart:mock` **PASS 100%** (0 lỗi).
2. Cả 4 firmware (`stm32h7`, `esp32-s3-gateway`, `esp32-cam` có `SpotLPR-V3` + OTA, `esp32-p4`) **build ra binary sạch 0 lỗi** và vừa khít phân vùng Flash/OTA tương ứng.
3. Luồng tích hợp end-to-end được xác minh tự động bằng script/test không cần thao tác tay:
   - `UART mock / simulator` → `ESP32-S3` logic → `MQTT` → `mqtt-bridge` → `Supabase` → `web-user` / `web-admin` / `mcp-worker`.
   - `web-admin` / `mcp-worker` (`control_gate_servo`) → `gate/command` → `ESP32-S3` → `STM32H7` (`cmd` Servo).
   - `ESP32-CAM` (`SpotLPR-V3` + 2-Pass Flash-Retry) chạy khớp `s3-cam.schema.json` và giữ sẵn Wi-Fi OTA (`POST /ota`).
4. Mọi thay đổi được commit gọn gàng theo từng bước lên `main` và có **báo cáo tổng kết buổi sáng** (`INTEGRATION-REPORT.md` ở thư mục gốc) ghi rõ: những gì đã xong, lệnh chạy demo khi bảo vệ, các file `.bin`/`.elf` sẵn sàng nạp, và bất kỳ bước phần cứng nào cần cắm dây thủ công.
