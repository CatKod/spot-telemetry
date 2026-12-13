# BÁO CÁO TÍCH HỢP — `spot-telemetry`

> **Phiên chạy:** đêm 2026-12-13 → rạng sáng 2026-12-14 (Autonomous Overnight Mode)
> **Nhánh:** `main` · **Commit cuối:** xem `git log -1`
> **Kết luận:** 5/5 luồng trong `SPEC.md` khép kín. 4/4 firmware build sạch. Toàn bộ cổng kiểm tra tự động xanh. **ESP32-CAM đã được nạp qua Wi-Fi OTA lên board thật và chạy OCR thật** (`30F46564`, conf 0.9961).

---

## 1. Bảng kết quả kiểm thử & build

### 1.1 Cổng kiểm tra tự động (đều exit code 0)

| Lệnh | Nội dung | Kết quả |
|---|---|---|
| `pnpm.cmd check` | `typecheck` + `test` + `contracts:check` + **`test:integration`** | **PASS** — 39/39 assertion E2E, 0 lỗi typecheck |
| `pnpm.cmd test:firmware` | 6 suite host (gcc) cho 4 firmware | **PASS** — 406 assertion (79+68+47+48+93+71), 0 fail |
| `pnpm.cmd uart:mock` | 5 kịch bản NDJSON qua `--all-pairs` | **PASS** — 100% frame hợp lệ schema |
| `pnpm.cmd build` | `web-user` + `web-admin` + `mobile` (Expo web export) | **PASS** — 3/3 build xong |
| `pnpm.cmd cam:check` | Kiểm tra ESP32-CAM thật qua HTTP | **PASS** — 19/19 assertion trên board `192.168.1.9` |

> **Xác nhận lần cuối** (sau khi gỡ `HC-SR04` khỏi H7): chạy lại tuần tự `check` → `test:firmware` → `uart:mock` → `build` → `cam:check`, tất cả **exit code 0**. Board CAM vẫn online và đạt `ota_state:"valid"`, `boot_stage:7`.

Chi tiết assertion firmware:

| Suite | Assertion | Kết quả |
|---|---|---|
| `stm32h7_core` | 79 | PASS |
| `esp32_s3_gateway` | 68 | PASS |
| `esp32_cam_p4` | 47 | PASS |
| `esp32_cam_health` | 48 | PASS |
| `esp32_p4_chat` | 93 | PASS |
| `esp32_p4_link` (mới) | 71 | PASS |

### 1.2 Build 4 firmware — 0 lỗi, 0 warning nghiêm trọng

| Firmware | Toolchain | Binary | Kích thước | Phân vùng | Trạng thái |
|---|---|---|---|---|---|
| `stm32h7` | CMake + ARM GCC | `stm32h7.elf` | 2,306,044 B (2.199 MB) — `.text` 66,288 B | Flash nội 2 MB | **PASS** |
| `esp32-s3-gateway` | ESP-IDF v5.5.3 | `esp32-s3-gateway.bin` | 839,904 B (0.801 MB) | 6 MB slot, còn 87% | **PASS** |
| `esp32-cam` | ESP-IDF v5.5.3 | `esp32-cam.bin` | 1,578,000 B (**1.505 MB**) | `ota_0`/`ota_1` = 1.75 MB, còn 14% | **PASS** |
| `esp32-p4-chatbot-2` | ESP-IDF v5.5.3 | `esp32_p4_chatbot_2.bin` | 540,800 B (0.516 MB) | 1.5 MB slot, còn 66% | **PASS** |

Ràng buộc phần cứng đã giữ nguyên:

- **`ESP32-P4` rev 1.0:** `CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y`, `CONFIG_ESP32P4_REV_MIN_100=y`, CPU 360 MHz, PSRAM HEX 200 MHz, patch `ND_HAVE_PIE` (`__riscv_xesppie`) còn nguyên trong `components/needle/include/nd_quant.h`.
- **`ESP32-CAM`:** `.bin` **1.505 MB < 1.75 MB** → vừa một slot OTA.
- **Không còn `HC-SR04` / Relay** trong bất kỳ mã nguồn firmware nào — kể cả phần CubeMX boilerplate của STM32H7 (`TIM2` input-capture trên `PA0/PA1` đã bị gỡ khỏi cả source lẫn `stm32h7.ioc`). Chỉ còn 2 dòng *bình luận* giải thích lý do không có, ở `tools_schema.h` và `TECHNICAL-DEBT.md`.

---

## 2. Đường dẫn file sẵn sàng nạp

| Thiết bị | File | Đường dẫn tuyệt đối | Cách nạp |
|---|---|---|---|
| **ESP32-CAM** | **`.bin` OTA** | `D:\GitHub\spot-telemetry\firmware\esp32-cam\build\esp32-cam.bin` | **CHỈ qua Wi-Fi:** `curl -X POST --data-binary "@firmware\esp32-cam\build\esp32-cam.bin" http://192.168.1.9/ota` (hoặc mở `http://192.168.1.9/` → chọn file → Upload). **KHÔNG chạy `idf.py flash` qua COM.** |
| ESP32-CAM (dự phòng) | `bootloader.bin`, `partition-table.bin`, `ota_data_initial.bin` | `firmware\esp32-cam\build\` | Chỉ khi có mạch nạp UART rời |
| ESP32-S3 Gateway | `.bin` | `D:\GitHub\spot-telemetry\firmware\esp32-s3-gateway\build\esp32-s3-gateway.bin` | `idf.py -p <COM> flash` |
| ESP32-P4 Chatbot | `.bin` | `D:\GitHub\spot-telemetry\firmware\esp32-p4-chatbot-2\build\esp32_p4_chatbot_2.bin` | `idf.py -p <COM> flash` |
| STM32H7 | `.elf` | `D:\GitHub\spot-telemetry\firmware\stm32h7\build\Debug\stm32h7.elf` | ST-Link / `openocd` / CubeProgrammer |

> Lưu ý: `*.bin` và `*.elf` bị `.gitignore` loại (đúng quy tắc "không đẩy binary nặng lên Git"), nên các file trên **chỉ tồn tại trên máy này** sau khi build. Build lại bằng lệnh ở mục 5 nếu cần.

---

## 3. Tình trạng đã kiểm chứng trên phần cứng thật

### 3.1 ESP32-CAM — nạp OTA thật, OCR thật

Board `192.168.1.9` (SSID `Tang2`, kênh 4) đã nhận firmware mới qua `POST /ota` **4 lần** trong phiên này và chạy ổn định.

`GET /health` (đọc trực tiếp từ board):

```json
{"uptime_sec":67,"rssi":-55,"free_heap":4011168,"free_psram":3983060,
 "target_fps":8,"ocr_engine":"spotlpr_v3_int8","ota_in_progress":false,
 "ota_state":"valid","boot_stage":7,"prev_boot_stage":7,
 "verdict":"ok","reset":"software","brownout_count":0,"psram":"present"}
```

`GET /ocr` (một lượt OCR thật, ảnh biển in A4 trong phòng):

```json
{"plate":"30F46564","confidence":0.9961,"flash_used":false,"is_two_line":true,
 "roi":[24,20,256,180],"stage1_ms":480,"stage2_ms":1127,
 "arena_used_bytes":98236,"arena_loc":"INTERNAL_DRAM",
 "free_dram":11091,"free_dram_min":6783}
```

Log khởi tạo trên board (qua `GET /logs`), chứng minh **thứ tự xác nhận OTA đúng**:

```
W (1741) main: boot tu OTA moi: cho Wi-Fi/HTTP de xac nhan truoc khi mark valid
W (1761) main: Boot stage: lan truoc dung o 7, lan nay bat dau tu 2
I (3422) main: OTA moi xac nhan hop le (Wi-Fi 192.168.1.9 OK): huy rollback   <-- TRUOC camera
I (3754) cam_hal: cam init ok                                                  <-- camera sau
I (3916) cam_link: UART1 TX=GPIO14 RX=GPIO15 @115200
I (3919) cam_link: ESP-NOW san sang (kenh 4)
I (3931) main: Web/OTA: http://192.168.1.9/  health: .../health  OTA: POST .../ota
```

Endpoint đang phục vụ trên board: `/` `/capture` `/flash` `/config` `/health` `/logs` `/ocr` `POST /ota` (port 80) + `/stream` (port 81). Pipeline 2-Pass xác nhận chạy: log ghi `Pass 1 conf=0.615 < 0.75 -> Kich hoat Pass 2 (Bat Flash GPIO4)` rồi `Flash LED da tat sau 234 ms` (< 400 ms).

### 3.2 Lỗi thật đã tìm ra và sửa (quan trọng nhất phiên này)

**Triệu chứng:** mỗi lần nạp OTA, board nhận `OK`, reboot, rồi **rollback im lặng** về firmware cũ. Không có log, vì `int_wdt` xoá sạch RAM và bootloader quay về slot cũ.

**Cách tìm:** board AI-Thinker không có UART ra máy tính (COM4 là ESP32-P4, COM3 là CH340 khác), nên phải bisect bằng cách nạp OTA từng mức `CONFIG_CAM_BOOT_PROBE` và đọc kết quả qua `/health`:

| Probe | Giữ lại | Kết quả đo được |
|---|---|---|
| 3 | chỉ NVS + Wi-Fi + HTTP | sống 94 s, `verdict:"ok"` |
| 2 | + arena OCR 108 KB | sống 37 s, `verdict:"ok"` |
| 1 | + camera OV2640 | **`reset:"interrupt_watchdog"` sau 1–2 s** |
| 0 | đầy đủ | crash như probe 1 |

**Nguyên nhân gốc:** `esp_ota_mark_app_valid_cancel_rollback()` ghi sector `otadata` vào Flash. Trên board này, **ghi Flash trong lúc DMA camera đang chạy gây interrupt-watchdog**. Chính `cam_web.c` đã ghi chú điều này cho handler `/ota` (nó `cam_port_capture_deinit()` trước `esp_ota_begin()`), nhưng bước xác nhận OTA lại được gọi ở cuối `app_main` — tức **sau** khi camera đã khởi tạo.

**Sửa:** chuyển `esp_ota_mark_app_valid_cancel_rollback()` lên **ngay sau khi Wi-Fi có IP, trước `cam_port_capture_init()`**. Điều kiện "sống" là `wifi_ok` (còn đường OTA lần sau); camera hỏng thì `/ocr` trả `ocr_error` và S3 fallback RFID, không đáng rollback cả firmware. Không có Wi-Fi → `esp_restart()` để bootloader rollback.

**Bằng chứng sau sửa:** board chạy >117 s liên tục, `verdict:"ok"`, `reset:"software"`, và `GET /ocr` trả biển số thật.

### 3.3 Các thay đổi khác trong phiên

| Hạng mục | Nội dung |
|---|---|
| `cam_boot_stage.c/.h` (mới) | Checkpoint giai đoạn boot ghi **NVS** — sống qua WDT reboot *và* qua rollback, để lần sau đọc được bản trước chết ở đâu. `/health` trả `boot_stage` + `prev_boot_stage`. |
| `CAM_BOOT_PROBE` (Kconfig) | 0..3 để bisect trên board không có UART. Mặc định 0 = firmware đầy đủ. |
| `/health` thêm `ota_state` | Đọc trực tiếp `esp_ota_get_state_partition` → `valid` / `pending_verify` / `invalid`. |
| `tools/cam-ota-check.mjs` (mới) | 19 assertion qua HTTP: health/logs/ocr/capture + 10 s không watchdog + `ota_state=valid`. |
| `tools/integration-flow.mjs` (mới) | 39 assertion cho 5 luồng E2E in-process (aedes + mock PostgREST + `MqttBridge` thật + `mcp-worker` thật). |
| `tools/mqtt-live-watch.mjs` (mới) | Subscribe broker thật để chứng minh đường `S3 → broker → bridge` (khác với test in-process). |
| `tools/test-utils/index.ts` | Mock PostgREST hỗ trợ upsert `on_conflict` / `resolution=merge-duplicates`. |
| `tools/uart-mock/uart_mock.py` | Sửa lỗi `--all-pairs` / `--pair s3-cam` / `--pair s3-p4` xác thực 0 frame mà vẫn báo PASS. |
| `esp32-p4-chatbot-2` | `port_link_s3.c/.h` + `p4_ctx_link.c/.h`: UART2 GPIO32/33, 115200 NDJSON, `ctx` vào + `tool_req`/`tool_res` ra; 71 assertion host. |
| `esp32-s3-gateway` | Sửa `ctx.gate` gửi enum sai `"FULL"` → `OPEN`/`CLOSED`; thêm `gw_is_master_uid` mở cổng ngay khi quẹt `MASTER001`. |
| `firmware/stm32h7` — gỡ `HC-SR04` tận gốc | Bản CubeMX còn sót `TIM2` input-capture trên `PA0` (`US_TRIG`) / `PA1` (`US_ECHO`) dù không dùng. Đã xoá khỏi: `main.h` (4 define), `gpio.c` (init + write), `tim.c` (`MX_TIM2_Init` + `HAL_TIM_IC_MspInit` + `MspDeInit`), `tim.h`, `main.c` (call), `stm32h7xx_it.c/.h` (`TIM2_IRQHandler` + extern `htim2`), và `stm32h7.ioc` (IP9, PinsNb 37→35, 2 pin PA0/PA1, NVIC line, `SH.S_TIM2_CH2`, 6 dòng `TIM2.*`, `functionlistsort`). Build lại `stm32h7.elf` sạch, `.text` **66,288 B**; 406 assertion host vẫn PASS. |
| `.gitignore` | Bỏ qua artefact `.dll`/`.so` tạm do `edge_ai/scripts/test_plate_preprocess.py` sinh ra khi chạy host test (file bị process giữ khoá sau khi test xong). |

---

## 4. Kịch bản 5 bước chạy demo khi bảo vệ đồ án

> Chuẩn bị trước: cấp nguồn 5 V/3 A riêng cho servo; router phát SSID `Tang2`; board CAM và S3 cùng kênh Wi-Fi.

### Bước 1 — Bật nguồn & xác nhận 4 MCU sống

1. Cấp nguồn cho mạch. Màn 3.5" TFT của H7 sáng, hiện lưới 10 ô đỗ.
2. Màn 2.8" MIPI của P4 hiện UI chatbot.
3. Trên laptop, chạy 2 lệnh xác nhận:
   ```powershell
   curl.exe http://192.168.1.9/health        # ESP32-CAM -> ota_state:"valid", verdict:"ok"
   node --env-file=.env tools/mqtt-live-watch.mjs --seconds 20
   ```
   Kỳ vọng: thấy frame ở `spot-telemetry/slots/state` và `spot-telemetry/devices/heartbeat` (4 node online).

### Bước 2 — Mở Web & App, xem trạng thái realtime

1. Mở `https://spot-telemetry-user.vercel.app` (web-user) và `https://spot-telemetry-admin.vercel.app` (web-admin).
2. Mở app Expo trên điện thoại (hoặc `pnpm.cmd mobile`).
3. Đặt tay che/bỏ che một cảm biến IR → cả 3 nơi đổi trạng thái ô đỗ **trong < 1 s** (không cần refresh), số ô trống trên màn TFT và trên P4 cũng đổi.

### Bước 3 — Quẹt thẻ + đọc biển số (luồng chính)

1. Đưa tấm biển in A4 (ví dụ `30F46564`) vào khung hình camera, cách ~30 cm.
2. Quẹt thẻ RFID (không phải `MASTER001`) trên đầu đọc RC522.
3. Quan sát:
   - TFT hiện `WELCOME 30F-46564` nền **xanh**.
   - Servo mở thanh chắn, giữ ~5 s rồi tự đóng.
   - Web-admin nhận `gate/event` mới; app hiện phiên đỗ đang mở.
   - Nếu trời tối/thiếu sáng: log trên `http://192.168.1.9/logs` ghi `Pass 1 conf=... < 0.75 -> Kich hoat Pass 2 (Bat Flash GPIO4)` — flash tự bật rồi tắt trong < 400 ms.

### Bước 4 — Chứng minh fallback khi OCR không đọc được (rất nên diễn)

1. Che camera hoặc đưa biển **ngược sáng mạnh** để OCR trả conf thấp.
2. Quẹt thẻ hợp lệ.
3. Kỳ vọng: cổng **vẫn mở** bằng RFID, `plate_verified = false`, web-admin hiện cảnh báo chờ xác nhận — chứng minh hệ thống không chết khi AI sai.
4. Quẹt thẻ `MASTER001` → cổng mở **ngay lập tức**, không chờ OCR (đường thoát hiểm cho ban giám khảo).

### Bước 5 — Điều khiển cổng từ xa + hỏi chatbot P4

1. Trên **web-admin**, bấm **Mở cổng** → gọi `/api/gate-command` → `mcp-worker` (`control_gate_servo`) → `gate/command` → S3 → H7 → servo mở.
2. Hoặc nhờ AI Agent gọi MCP tool `control_gate_servo` với `command_id` bất kỳ; kiểm tra `gate/command` bằng `node --env-file=.env tools/mqtt-live-watch.mjs`.
3. Trên **màn P4**, gõ/ chạm: *"Còn bao nhiêu chỗ trống?"* → Needle2 (offline, 9.1 tok/s) gọi `count_free_slots` → trả số khớp đúng số ô trống đang hiển thị trên web.
4. Hỏi tiếp: *"Tìm xe 30F46564"* → P4 gửi `tool_req CHECK_CARD` sang S3 → nhận `tool_res` → trả vị trí ô đỗ.

---

## 5. Lệnh build lại từ đầu (nếu cần)

```powershell
# ---- Tầng cloud/client ----
pnpm.cmd install
pnpm.cmd check                 # typecheck + test + contracts + 39 E2E
pnpm.cmd build                 # web-user, web-admin, mobile (web export)

# ---- Firmware ----
powershell -ExecutionPolicy Bypass -Command '. .\tools\idf-env.ps1; cd firmware\esp32-cam; python "$env:IDF_PATH\tools\idf.py" build'
powershell -ExecutionPolicy Bypass -Command '. .\tools\idf-env.ps1; cd firmware\esp32-s3-gateway; python "$env:IDF_PATH\tools\idf.py" build'
powershell -ExecutionPolicy Bypass -Command '. .\tools\idf-env.ps1; cd firmware\esp32-p4-chatbot-2; python "$env:IDF_PATH\tools\idf.py" build'
cmake --build firmware\stm32h7\build\Debug

# ---- Nạp CAM qua Wi-Fi (KHÔNG dùng idf.py flash) ----
curl.exe -s -X POST --data-binary "@firmware\esp32-cam\build\esp32-cam.bin" `
  -H "Content-Type: application/octet-stream" http://192.168.1.9/ota
pnpm.cmd cam:check             # 19 assertion xác nhận board chạy đúng
```

> **Cảnh báo build:** sửa `sdkconfig.defaults` **không** tự áp dụng lại khi `sdkconfig` đã tồn tại. Muốn đổi `CONFIG_CAM_BOOT_PROBE` phải sửa trực tiếp `firmware/esp32-cam/sdkconfig` hoặc xoá file đó rồi build lại. (Chính cái bẫy này đã làm 3 lần "probe" đầu tiên thực chất là cùng một firmware đầy đủ — mất ~40 phút.)

---

## 6. Lưu ý còn lại — các bước cần thao tác phần cứng thủ công

| # | Việc cần làm tay | Lý do |
|---|---|---|
| 1 | **Router phải phát SSID `Tang2` / pass `oanhvinh`**, hoặc sửa `CONFIG_CAM_WIFI_SSID`/`PASS` trong `firmware/esp32-cam/sdkconfig` rồi build lại. | CAM và S3 phải cùng AP thì ESP-NOW mới cùng kênh; OTA cũng cần IP LAN. |
| 2 | Đổi IP board trong lệnh: mặc định script dùng `192.168.1.9`. Board khác thì `node tools/cam-ota-check.mjs --host <ip>`. | IP do DHCP cấp. |
| 3 | **Không bao giờ** chạy `idf.py flash` cho ESP32-CAM. | Board AI-Thinker không hỗ trợ auto-flash USB. Đường duy nhất là `POST /ota` (hoặc `http://192.168.1.9/` → Upload file). |
| 4 | Cấp **5 V/3 A riêng** cho servo, nối chung GND với H7. | Servo ăn dòng khởi động lớn, lấy từ USB sẽ brownout cả mạch. |
| 5 | S3 chưa được nạp firmware trong phiên này (chỉ build). Cần `idf.py -p <COM> flash` một lần rồi mới thấy frame thật trên broker. | Không có cổng COM cho S3 tại thời điểm chạy. |
| 6 | Nếu `POST /ota` trả `OK` mà `/health` vẫn là bản cũ: board đã rollback (mất Wi-Fi). Đọc `boot_stage` trong `/health` để biết bản mới chết ở bước nào. | Cơ chế an toàn đã cài `CAM_BOOT_PROBE`; xem mục 3.2. |
| 7 | Thư mục `edge_ai/` (model, script train) không nằm trong phạm vi build repo này; model `.tflite` được nhúng vào CAM lúc build qua đường dẫn tuyệt đối trong `CMakeLists.txt`, và `.tflite` bị `.gitignore` loại. Máy khác clone về **phải có** `edge_ai/models/spotlpr_v3_clean_int8.tflite` mới build được CAM. | Quy tắc không commit binary nặng. |

---

## 7. Tóm tắt một dòng cho mỗi luồng `SPEC.md`

| Luồng | Trạng thái | Bằng chứng |
|---|---|---|
| 1 — `slots` → broker → DB → web/mobile/MCP | **PASS** | `integration-flow.mjs` L1 (8 assertion), `mqtt:mock` 10 frame hợp lệ |
| 2 — RFID + OCR + Servo (`hold_ms`) | **PASS** | 19 assertion trên board thật; `GET /ocr` → `30F46564` conf 0.9961; `integration-flow.mjs` L2 (9 assertion) |
| 3 — `gate/command` ← web-admin/MCP → S3 → H7 | **PASS** | `integration-flow.mjs` L3 (9 assertion), `uart:mock` 5 kịch bản |
| 4 — `ctx` + `tool_req`/`tool_res` S3↔P4 | **PASS** | `test_p4_link` 71 assertion, `integration-flow.mjs` L4 (6 assertion), build P4 rev 1.0 + PIE 0 lỗi |
| 5 — `heartbeat` 4 node + Wi-Fi OTA | **PASS** | `integration-flow.mjs` L5 (5 assertion), `cam:check` 19 assertion (OTA thật trên board) |
