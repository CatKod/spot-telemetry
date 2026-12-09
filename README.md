# spot-telemetry

> **Hệ thống Bãi Đỗ Xe Thông Minh** — mô hình đồ án môn học, 10 chỗ đỗ, 4 MCU, MQTT, Supabase, MCP Server (Cloudflare), Web & Mobile.

Repo hiện tại đã hoàn tất **Bước 1 (chốt nền `contracts/`)** và **Bước 2 (Core)** + **Bước 3 (Client)** — schema SQL + RLS + storage + realtime, JSON Schema cho UART/MQTT, TS types sinh từ DB, logic ứng dụng cho cả 4 MCU (284 test C), `mqtt-bridge`, `mcp-worker`, và 3 client app (`web-user`, `web-admin`, `mobile`). Phần còn lại là **Bước 4 — ghép phần cứng thật**.

---

## 1. Mục tiêu dự án

Xây dựng một bãi đỗ xe thông minh 10 ô theo mô hình sa bàn, tự động nhận diện xe ra/vào, đối chiếu thẻ RFID với biển số (OCR), đồng bộ trạng thái real-time lên Web/Mobile, và cho phép điều khiển cổng từ xa kèm chatbot offline tại chỗ.

Tài liệu kiến trúc chi tiết (đầy đủ, tiếng Việt) nằm ở [`PROJECT_IDEA.md`](./PROJECT_IDEA.md).

## 2. Kiến trúc tổng thể

```mermaid
flowchart LR
    subgraph Edge["Tầng Edge (4 MCU)"]
        H7["STM32H7\n10x IR + Siêu âm + RFID\nServo + TFT 3.5\"]
        CAM["ESP32-CAM\nChụp & OCR biển số"]
        S3["ESP32-S3\nMQTT Gateway"]
        P4["ESP32-P4\nChatbot offline"]
    end

    H7 <-->|UART| S3
    CAM <-->|UART| S3
    S3 <-->|UART ctx| P4

    S3 <-->|Wi-Fi / MQTT| MQTT["MQTT Server riêng"]
    MQTT <--> BRIDGE["services/mqtt-bridge"]
    BRIDGE <--> SB["Supabase\nPostgreSQL + Auth + Realtime"]

    SB --> APP["apps/mobile"]
    SB --> WEBU["apps/web-user"]
    SB --> WEBA["apps/web-admin"]

    SB <--> MCP["services/mcp-worker\n(Cloudflare Worker)"]
    MCP <--> AI["AI Agent / LLM Client"]
```

**Điểm cốt lõi:** chỉ `ESP32-S3` được phép nối MQTT Server. Toàn bộ luồng lệnh đi xuống phần cứng đều đi qua S3 → UART → STM32H7.

### Vai trò 4 MCU

| MCU | Ngoại vi chính | Nhiệm vụ |
| :--- | :--- | :--- |
| **STM32H7** (không Wi-Fi) | 10 GPIO IR, siêu âm (TIM2 IC), RFID (SPI1), TFT 3.5" (SPI2), Servo (TIM3 CH1), USART1 | Bộ điều phối I/O thời gian thực: đọc cảm biến, debounce, điều khiển barrier, hiển thị TFT |
| **ESP32-CAM** | Camera, UART | Edge AI: chụp & OCR biển số khi được trigger |
| **ESP32-S3** | Wi-Fi, 3 cổng UART | MQTT Gateway trung tâm: gom dữ liệu, publish JSON, nhận lệnh từ server |
| **ESP32-P4** (rev 1.0) | MIPI-DSI 2.7", UART | Embedded chatbot offline (model ~28–50MB), nhận context thực tế qua UART |

## 3. Cấu trúc thư mục (Contract-First Monorepo)

```text
spot-telemetry/
├── PROJECT_IDEA.md          # Kiến trúc tổng thể (nguồn ý tưởng chuẩn)
├── README.md                # File này
├── .env.example             # Mẫu biến môi trường
├── pnpm-workspace.yaml      # Workspace pnpm (apps, services, packages, tools/mqtt-simulator)
│
├── contracts/               # [READ-ONLY khi code song song] Nguồn chân lý duy nhất
│   ├── uart-protocol/       # JSON Schema cho 4 nhánh UART giữa 4 MCU
│   ├── mqtt-topics/         # Topic + JSON Schema payload MQTT
│   ├── database/            # 0001_schema.sql, 0002_rls_grants.sql, types.ts
│   └── mcp-tools/           # Schema tool của MCP Server
│
├── firmware/                # Tầng nhúng — mỗi MCU 1 project độc lập
│   ├── stm32h7/             # [CÓ CODE] CubeMX + parking_core + uart_ndjson
│   ├── esp32-cam/           # [CÓ CODE] ESP-IDF — cam_core
│   ├── esp32-s3-gateway/    # [CÓ CODE] ESP-IDF — gateway_core + parking_core
│   ├── esp32-p4-chatbot/    # [CÓ CODE] ESP-IDF v5.5 — chatbot_core
│   └── test/                # Test C dùng chung (host GCC)
│
├── packages/                # Thư viện TS dùng chung
│   ├── shared-types/        # Type sinh từ contracts/ (Slot, Session, GateEvent, DeviceStatus)
│   ├── supabase-client/     # Factory client + query helpers + realtime subscription
│   └── parking-utils/       # normalizePlate, levenshteinDistance, isPlateFuzzyMatch
│
├── services/                # Tầng backend
│   ├── mqtt-bridge/         # [CÓ CODE] MQTT ↔ Supabase, đối chiếu biển số, tạo/đóng session
│   └── mcp-worker/          # [CÓ CODE] MCP Server trên Cloudflare Worker (5 tool)
│
├── apps/                    # Tầng giao diện
│   ├── web-user/            # [CÓ CODE] Tra cứu 10 ô real-time
│   ├── web-admin/           # [CÓ CODE] Giám sát, fallback queue, điều khiển Servo
│   │                        #   + API route POST /api/gate-command
│   └── mobile/              # [CÓ CODE] App Android & iOS
│
├── tools/                   # Công cụ test không cần phần cứng
│   ├── mqtt-simulator/      # [CÓ CODE] Giả lập ESP32-S3 bắn MQTT
│   ├── uart-mock/           # [CÓ CODE] Script Python giả lập luồng NDJSON UART
│   ├── test-utils/          # Broker aedes + mock PostgREST chạy in-process
│   └── mock-supabase-server.mjs / mock-mcp-worker.mjs  # Server giả để test UI tay
│
└── docs/
    ├── pinout-diagram.md    # Sơ đồ nối dây & pinout 4 MCU
    ├── deployment.md        # Hướng dẫn deploy
    ├── hardware-bringup-checklist.md     # Checklist khi có mạch thật
    └── development-without-hardware.md   # Chạy stack khi chưa có phần cứng
```

**Nguyên tắc bất di bất dịch:** mỗi AI/người chỉ sửa trong **1 thư mục module duy nhất**. `contracts/` là read-only khi chạy song song. Không app nào import trực tiếp code của app khác — logic chung phải nằm trong `packages/`.

## 4. Trạng thái hiện tại

### Đã có nội dung thực sự

| Hạng mục | Trạng thái |
| :--- | :--- |
| Kiến trúc tổng thể | ✅ `PROJECT_IDEA.md` đầy đủ |
| Contract UART (NDJSON) | ✅ JSON Schema cho cả 4 nhánh (H7↔S3, S3↔CAM, S3↔P4) + bảng fallback |
| Contract MQTT | ✅ 4 topic + JSON Schema (`slots`, `gate/event`, `gate/command`, `heartbeat`) |
| Schema database | ✅ `0001_schema.sql` (5 bảng, 5 enum, index, trigger, seed) — **idempotent** |
| RLS + Grants | ✅ `0002_rls_grants.sql` — 13 policy, 3 role, bucket `plate-images`, realtime publication |
| TS types từ DB | ✅ `contracts/database/types.ts` (shape `supabase gen types`) |
| Contract MCP tools | ✅ 5 tool với **input + output schema** + annotations |
| `packages/shared-types` | ✅ Interface DB + wire types (MQTT payload, UART frame) |
| `packages/parking-utils` | ✅ `normalizePlate`, `levenshteinDistance`, `isPlateFuzzyMatch`, `matchPlate`, `calculateFee` |
| `packages/supabase-client` | ✅ Client factory (browser/server) + query helpers + realtime subscription |
| `firmware/stm32h7` | ✅ `parking_core.c` + `uart_ndjson.c` + **`port/` HAL thật**: `slot_io`, `ultrasonic`, `rc522`, `servo`, `tft_st7796`, `uart_link`, `app` — build ra `.elf` 70 660 B text |
| Pinout & nối dây | ✅ `docs/pinout-diagram.md` + `.ioc` khớp |
| Verify tự động | ✅ `pnpm contracts:check` — validate schema + apply SQL 2 lần vào Postgres thật |
| `firmware/esp32-s3-gateway` | ✅ `gateway_core.c` (quyết định cổng, fuzzy match biển số, framing servo) |
| `firmware/esp32-cam` | ✅ `cam_core.c` + app ESP-IDF: `cam_link` (UART1 + ESP-NOW), `cam_port_capture` (`esp32-camera`), `cam_port_ocr` (**stub có chủ đích**) |
| `firmware/esp32-p4-chatbot` | ✅ `chatbot_core` + `chatbot_intent`/`reply`/`parse` (chatbot luật tiếng Việt, 93 test host) + **UI EEZ Studio 480×640 trên MIPI-DSI ST7701S** — đã nạp, màn hình chạy đúng |
| `services/mqtt-bridge` | ✅ MQTT ↔ Supabase: upsert slot, tạo/đóng session, ghi `gate_events`, heartbeat |
| `services/mcp-worker` | ✅ Cloudflare Worker MCP — 5 tool theo `contracts/mcp-tools/tools.json` |
| `apps/web-user` | ✅ Vite + React 19 — bản đồ 10 ô, tra cứu biển số / RFID, realtime |
| `apps/web-admin` | ✅ Vite + React 19 — giám sát, hàng đợi fallback, điều khiển servo, API route `/api/gate-command` |
| `apps/mobile` | ✅ Expo SDK 58 — bản đồ, tra cứu, danh sách phiên, nhật ký sự kiện |
| `tools/mqtt-simulator` | ✅ Giả lập ESP32-S3 (PRNG có seed) |
| `tools/uart-mock` | ✅ Mock Python cho 3 nhánh UART NDJSON, 5 kịch bản |
| `tools/test-utils` | ✅ Broker aedes + mock PostgREST chạy in-process cho test |
| Test | ✅ 46 test Node + 284 test C (host GCC) + `contracts:check` |

### Chưa có gì (cần làm)

- **Bước 4 — tích hợp phần cứng thật**: nối UART thật, flash ESP-IDF, chạy end-to-end
  Siêu âm → CAM → RFID → MQTT → Supabase → Web/App.
  Checklist: [`docs/hardware-bringup-checklist.md`](./docs/hardware-bringup-checklist.md).
- **Engine OCR thật** cho `esp32-cam`: hiện `cam_port_ocr_read()` trả `false` có chủ
  đích, mỗi `capture` sinh `ocr_error` và S3 rơi vào fallback RFID.
- **Cảm ứng CST826** cho màn P4: chưa có bản đồ chân I2C trên board, và chưa có
  component chính thức trong `esp-bsp`.
- AI Agent client dùng `services/mcp-worker` (chưa có trong repo).
- CI/CD, lint config.

## 5. Hợp đồng giao tiếp (rút gọn)

### 5.1 UART — NDJSON, 115200 bps, kết thúc `\n`

| Hướng | Payload ví dụ |
| :--- | :--- |
| H7 → S3 | `{"type":"slots","mask":"1010011000","free":6}` |
| H7 → S3 | `{"type":"gate_trigger","present":true}` |
| H7 → S3 | `{"type":"rfid","uid":"A1B2C3D4","dir":"IN"}` |
| S3 → H7 | `{"type":"cmd","servo":"OPEN","tft_msg":"WELCOME 51A-12345"}` |
| S3 → CAM | `{"type":"capture","req_id":"req_001"}` |
| CAM → S3 | `{"type":"ocr_result","req_id":"req_001","plate":"51A12345","conf":0.91}` |
| S3 → P4 | `{"type":"ctx","free":4,"occupied":[1,2,3,5,6,7],"gate":"CLOSED"}` |
| P4 → S3 | `{"type":"tool_req","tool":"GET_SLOTS"}` |

### 5.2 MQTT — prefix mặc định `spot-telemetry`

| Topic | Chiều | QoS | Retain |
| :--- | :--- | :--- | :--- |
| `{prefix}/slots/state` | MCU → Server | 1 | true |
| `{prefix}/gate/event` | MCU → Server | 1 | false |
| `{prefix}/gate/command` | Server → MCU | 1 | false |
| `{prefix}/devices/heartbeat` | MCU → Server | 0 | true |

### 5.3 Database (Supabase)

`parking_slots` (10 ô) · `rfid_cards` · `parking_sessions` · `gate_events` · `device_status` (4 MCU).
Enum: `slot_status`, `session_status`, `gate_direction`, `device_node_id`.

### 5.4 MCP tools

`get_parking_status` · `get_active_sessions` · `get_gate_events` · `get_device_health` · `control_gate_servo`.

## 6. Nghiệp vụ cốt lõi

**RFID làm khóa chính, biển số làm lớp xác thực & đối chiếu.**

- **Xe VÀO:** siêu âm phát hiện xe → trigger CAM chụp/OCR → quẹt RFID → nếu bãi còn chỗ và thẻ hợp lệ thì mở Servo, ghi session `ACTIVE`.
  - *Fallback:* CAM mờ/timeout → vẫn cho qua bằng RFID, đánh dấu `plate_verified = false`, cảnh báo lên Web Admin để sửa tay.
- **Xe RA:** siêu âm → CAM OCR `plate_out` → quẹt RFID → đối chiếu session `ACTIVE` với fuzzy match Levenshtein ≤ 1 (chịu lỗi OCR `8`/`B`, `0`/`O`).
  - *Fallback:* không khớp → **không** tự động mở Servo, hiện cảnh báo trên TFT + Web Admin; Admin bấm "Xác nhận mở cống" (MQTT → S3 → H7 → Servo) hoặc quẹt thẻ Master tại mô hình.
- **Chế độ FULL:** 10/10 ô có xe → TFT báo `FULL`, Servo từ chối mở cho xe vào (trừ khi Admin mở thủ công).
- **Chống kẹp thanh chắn:** sau khi mở, chờ siêu âm hết vật cản + thêm 1–2s mới hạ thanh chắn.

## 7. Pinout phần cứng (tóm tắt)

| STM32H7 (STM32H723ZGTx, LQFP144) | Chân |
| :--- | :--- |
| IR ô 1–10 (2 bộ dò line) | `PE0` … `PE9` (Input, No-Pull) |
| Siêu âm HC-SR04 | `PA0` (TRIG, Output) · `PA1` (ECHO → TIM2_CH2 Input Capture) |
| RFID RC522 (SPI1) | `PA5` SCK · `PA6` MISO · `PA7` MOSI · `PA4` CS · `PB0` RST |
| Servo (TIM3_CH1, 50Hz) | `PC6` (AF2) |
| TFT 3.5" (SPI2) | `PB13` SCK · `PB14` MISO · `PB15` MOSI · `PB12` CS · `PD8` DC · `PD9` RST · `PD10` BL |
| UART ↔ ESP32-S3 | `PA9` TX · `PA10` RX (USART1, 115200) — `PB10`/`PB11` nay la `I2C2` cho cảm ứng CTP |

| ESP32-S3 | Chân |
| :--- | :--- |
| UART0 ↔ STM32H7 | TX `GPIO43` · RX `GPIO44` |
| UART1 ↔ ESP32-CAM | TX `GPIO17` · RX `GPIO18` |
| UART2 ↔ ESP32-P4 | TX `GPIO8` · RX `GPIO9` |

Lưu ý nguồn: Servo và ESP32-CAM dùng **nguồn 5V ngoài (2–3A)**; RC522 cấp **3.3V**; `ECHO` HC-SR04 cần cầu phân áp 5V → 3.3V. Chi tiết: [`docs/pinout-diagram.md`](./docs/pinout-diagram.md).

## 8. Cài đặt & chạy

### Yêu cầu

- Node.js ≥ 20, pnpm ≥ 9
- ARM GCC toolchain (`arm-none-eabi-gcc`) + CMake ≥ 3.22 + Ninja (cho firmware STM32H7)
- ESP-IDF (v5.5 trở lên) cho 3 node ESP32 — đã build được với v5.5.3
- `gcc`/`clang` cho host (chạy `pnpm test:firmware` — 284 test C không cần board).
  Trên Windows, `gcc` thường không có sẵn trong `PATH`; đặt `CC` trỏ tới đường dẫn đầy đủ.
- Supabase project + MQTT Broker riêng

### Cấu hình biến môi trường

```bash
cp .env.example .env
# điền MQTT_HOST/PORT/USER/PASS, MQTT_TOPIC_PREFIX,
#      SUPABASE_URL, SUPABASE_ANON_KEY, SUPABASE_SERVICE_ROLE_KEY
```

### Lệnh hiện có (ở root)

```bash
pnpm install          # cài dependency workspace
pnpm build            # build tất cả package có script "build"
pnpm typecheck        # typecheck các package TS
pnpm lint
pnpm test             # test Node (46 test) — bridge, mcp-worker, simulator, utils, web-admin
pnpm test:firmware    # test C trên host GCC (284 assertion)
pnpm sim:mqtt         # chạy MQTT simulator (giả lập ESP32-S3)
pnpm bridge           # chạy mqtt-bridge
pnpm web:user         # dev server web-user
pnpm web:admin        # dev server web-admin (có API route /api/gate-command)
pnpm mobile           # Expo dev server
pnpm contracts:check  # verify contracts: JSON Schema + SQL idempotent
pnpm check            # typecheck + test + contracts:check
```

### Verify contracts

```bash
pnpm contracts:validate   # parse + compile JSON Schema, validate payload mẫu, check nhất quán enum
pnpm contracts:verify-sql # apply SQL 2 lần vào Postgres thật (PGlite), assert cấu trúc
```

`contracts:verify-sql` dùng [PGlite](https://pglite.dev) — Postgres thật chạy trong WASM, không cần Docker hay tài khoản Supabase. Nó tự tạo role `anon` / `authenticated` / `service_role` và schema `storage` tối giản để mô phỏng nền tảng.

### Build firmware STM32H7

```bash
cd firmware/stm32h7
cmake --preset Debug
cmake --build --preset Debug
```

## 9. Lộ trình phát triển

Theo `PROJECT_IDEA.md` §7.3, chia làm 4 giai đoạn:

1. **Bước 1 (tuần tự — chốt nền):** ✅ **ĐÃ XONG** — `contracts/` đầy đủ: SQL idempotent + RLS + storage + realtime, JSON Schema UART/MQTT, TS types, 5 MCP tool có output schema, 2 lệnh verify tự động.
2. **Bước 2 (song song — Core):** ✅ **ĐÃ XONG** — 6 luồng độc lập: `firmware/stm32h7`, `firmware/esp32-cam`, `firmware/esp32-s3-gateway`, `firmware/esp32-p4-chatbot`, `services/mqtt-bridge` + `tools/mqtt-simulator`, `services/mcp-worker`.
3. **Bước 3 (song song — Client):** ✅ **ĐÃ XONG** — `apps/web-user`, `apps/web-admin` (kèm API route `/api/gate-command`), `apps/mobile`; cả 3 subscribe Supabase Realtime, polling là fallback.
4. **Bước 4 (tích hợp):** ⬜ chưa làm — ghép phần cứng thật, chạy end-to-end: Siêu âm → CAM → RFID → MQTT → Supabase → Web/App.

**Ưu tiên đề xuất cho bước tiếp theo:**

1. Gắn HAL thật cho từng board: GPIO/IR debounce, siêu âm TIM capture, RFID RC522 SPI, TFT ILI9488 SPI2.
2. Flash firmware ESP-IDF lên S3 / CAM / P4 — hiện mới có core logic portable.
3. Chạy end-to-end với phần cứng thật theo [`docs/hardware-bringup-checklist.md`](./docs/hardware-bringup-checklist.md).
4. Deploy thật: Supabase project, MQTT broker, `wrangler deploy` cho MCP Worker, Cloudflare Pages cho web.
5. Thêm AI Agent client dùng 5 MCP tool.

## 10. Nguyên tắc làm việc trong repo

- **Contracts là read-only** khi nhiều luồng code song song; mọi thay đổi phải được thống nhất trước rồi thông báo lại.
- **Cô lập theo thư mục sở hữu** — mỗi người/AI chỉ sửa 1 module duy nhất.
- **Mỗi module tự verify** — có build riêng (`CMakeLists.txt`, `package.json`, `wrangler.toml`) và lệnh kiểm tra riêng.
- **Không hardcode secret** — mọi thông tin nhạy cảm đọc từ `.env` / build flags.
- **Tách tiến độ firmware và software** — `tools/simulators` cho phép backend/web/app chạy được trước khi có mạch thật.

## 11. Tài liệu tham chiếu

| Tài liệu | Nội dung |
| :--- | :--- |
| [`PROJECT_IDEA.md`](./PROJECT_IDEA.md) | Kiến trúc tổng thể, luồng nghiệp vụ, phân vai 4 MCU, đề xuất chia luồng AI |
| [`docs/pinout-diagram.md`](./docs/pinout-diagram.md) | Sơ đồ nối dây, pinout chi tiết từng MCU, checklist đóng điện |
| [`docs/deployment.md`](./docs/deployment.md) | Hướng dẫn deploy Database → Bridge → MCP → Web → Mobile (kèm API route `/api/gate-command`) |
| [`docs/hardware-bringup-checklist.md`](./docs/hardware-bringup-checklist.md) | Checklist đóng điện & verify từng board khi có phần cứng |
| [`docs/development-without-hardware.md`](./docs/development-without-hardware.md) | Chạy toàn bộ stack khi chưa có mạch thật |
| [`contracts/README.md`](./contracts/README.md) | Mô tả contract và quy tắc read-only |
| [`contracts/uart-protocol/README.md`](./contracts/uart-protocol/README.md) | Spec UART NDJSON |
| [`contracts/mqtt-topics/README.md`](./contracts/mqtt-topics/README.md) | Bảng topic MQTT |

---

**Trạng thái:** Bước 1 + 2 + 3 xong — `contracts/` hoàn chỉnh, core logic 4 MCU, 2 service, 3 client app. Còn lại Bước 4 (ghép phần cứng thật).
**Ngày cập nhật:** 2026-12-08
