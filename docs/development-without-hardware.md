# Hướng Dẫn Phát Triển Không Cần Phần Cứng (`spot-telemetry`)

Hệ thống `spot-telemetry` được thiết kế theo hướng **contract-first** (`contracts/` là nguồn sự thật duy nhất), cho phép phát triển và kiểm thử đầy đủ tầng dịch vụ (`services/mqtt-bridge`, `services/mcp-worker`), thư viện dùng chung (`packages/*`) và các giao diện (`apps/*`) ngay trên máy lập trình mà **không cần bất kỳ board MCU nào**.

---

## 1. Kiến trúc chạy không cần phần cứng

```mermaid
flowchart LR
    SIM["tools/mqtt-simulator\n(Giả lập ESP32-S3 + STM32H7\n+ stub CAM / P4)"]
    UART["tools/uart-mock\n(Giả lập 3 cặp UART NDJSON)"]
    BROKER["MQTT Broker cục bộ\n(aedes trong tools/test-utils\nhoặc Mosquitto local)"]
    BRIDGE["services/mqtt-bridge\n(Đồng bộ MQTT ↔ DB)"]
    DB["Mock PostgREST\n(tools/test-utils/index.ts)\nhoặc Supabase"]
    MCP["services/mcp-worker\n(5 công cụ MCP)"]

    SIM <-->|MQTT 4 topic| BROKER
    BROKER <-->|MQTT 4 topic| BRIDGE
    BRIDGE <-->|REST /rest/v1/*| DB
    MCP <-->|REST /rest/v1/*| DB
    MCP -.->|gate/command| BROKER
    UART -.->|Kiểm thử riêng tầng UART| SIM
```

Các thành phần hạ tầng giả lập có sẵn trong repo:

- **Broker MQTT cục bộ (`aedes`)**: hàm `startTestBroker()` trong `tools/test-utils/index.ts` khởi chạy broker MQTT 3.1.1/5.0 trên `127.0.0.1` với cổng ngẫu nhiên, không cần cài dịch vụ ngoài.
- **Mock PostgREST (`startTestSupabase()`)**: cũng nằm trong `tools/test-utils/index.ts`, mô phỏng các endpoint `GET`, `POST`, `PATCH`, `DELETE` của `/rest/v1/<table>` cho 5 bảng (`parking_slots`, `rfid_cards`, `parking_sessions`, `gate_events`, `device_status`), hỗ trợ bộ lọc `eq`, `ilike`, header `Prefer: return=representation` và `Accept: application/vnd.pgrst.object+json` (dùng cho `maybeSingle()`/`single()`).
- **Xác thực SQL trên Postgres thật không cần Docker**: `pnpm contracts:verify-sql` chạy `contracts/database/0001_schema.sql` và `contracts/database/0002_rls_grants.sql` hai lần liên tiếp trên PGlite (Postgres WASM).
- **MQTT Simulator (`tools/mqtt-simulator`)**: giả lập `ESP32-S3` phát `{prefix}/slots/state`, `{prefix}/gate/event`, `{prefix}/devices/heartbeat` và nhận `{prefix}/gate/command`.

---

## 2. Quy trình 3 bước chạy hệ thống cục bộ

### Bước 1: Cài đặt phụ thuộc & kiểm tra contract

Yêu cầu: `Node.js >= 20`, `pnpm >= 9`, và `Python 3` (nếu dùng `tools/uart-mock`).

```bash
pnpm install
pnpm contracts:check
pnpm typecheck
```

Kỳ vọng:
- `pnpm contracts:check` chạy lần lượt `pnpm contracts:validate` (compile toàn bộ JSON Schema và kiểm tra nhất quán enum giữa schema MQTT với `0001_schema.sql`) và `pnpm contracts:verify-sql` (kiểm tra tính idempotent của SQL).
- `pnpm typecheck` không báo lỗi kiểu TypeScript trên toàn workspace.

### Bước 2: Chuẩn bị môi trường & chạy MQTT Broker + DB mock

Tạo tệp cấu hình biến môi trường cục bộ từ mẫu (không commit `.env`):

```bash
cp .env.example .env
```

Có hai chế độ vận hành không cần phần cứng:

1. **Chế độ kiểm thử tự động (khuyên dùng trong Bước 2 — không cần cài thêm broker hay tài khoản Supabase):**
   `tools/test-utils/index.ts` tự dựng cặp `aedes` (`startTestBroker()`) và mock PostgREST (`startTestSupabase()`) trong bộ nhớ ngay khi chạy test của `tools/mqtt-simulator`, `services/mqtt-bridge` và `services/mcp-worker`.
2. **Chế độ chạy tiến trình rời để quan sát log trực tiếp:**
   - Khởi động một MQTT Broker cục bộ lắng nghe ở `127.0.0.1:1883` (`[GIẢ ĐỊNH — cần xác minh]` ví dụ dùng Mosquitto cục bộ nếu đã cài):
     ```bash
     mosquitto -p 1883 -v
     ```
   - Điền `MQTT_HOST=127.0.0.1`, `MQTT_PORT=1883`, `MQTT_URL=mqtt://127.0.0.1:1883`, `MQTT_TOPIC_PREFIX=spot-telemetry` cùng `SUPABASE_URL`, `SUPABASE_SERVICE_ROLE_KEY` (nếu kết nối tới project Supabase dev) vào `.env`.

### Bước 3: Chạy simulator & bridge

Mở terminal thứ nhất chạy simulator (giả lập `ESP32-S3` đẩy trạng thái 10 ô và heartbeat lên broker):

```bash
pnpm sim:mqtt
```

Nếu muốn simulator tự thay đổi ngẫu nhiên trạng thái ô đỗ mỗi 5 giây (trên bash/zsh):

```bash
SIM_SLOT_CHANGE_MS=5000 pnpm sim:mqtt
```

Trên Windows PowerShell:

```powershell
$env:SIM_SLOT_CHANGE_MS="5000"; pnpm sim:mqtt
```

Mở terminal thứ hai chạy `services/mqtt-bridge` (đọc `MQTT_URL`, `MQTT_USER`, `MQTT_PASS`, `MQTT_TOPIC_PREFIX`, `SUPABASE_URL`, `SUPABASE_SERVICE_ROLE_KEY` từ `.env`):

```bash
pnpm bridge
```

(Tương đương `pnpm --filter @spot-telemetry/mqtt-bridge start`.)

---

## 3. Bảng ánh xạ phần cứng → thành phần thay thế

| Phần cứng thật | Thành phần thay thế khi không có board | Phạm vi mô phỏng |
| :--- | :--- | :--- |
| `STM32H7` (10 cảm biến IR, siêu âm `HC-SR04`, `RFID RC522`, Servo, `3.5" TFT`) | `tools/mqtt-simulator` (tầng MQTT) và `tools/uart-mock` (tầng UART) | Giả lập trạng thái 10 ô (`slots/state`, frame `slots`), sự kiện quẹt thẻ RFID/xe vào ra (`gate/event`, frame `rfid`/`gate_trigger`), heartbeat node `stm32h7`, nhận lệnh điều khiển cổng (`gate/command`, frame `cmd`). |
| `ESP32-CAM` (chụp ảnh & OCR biển số) | Stub OCR trong `tools/mqtt-simulator` và `tools/uart-mock` | Sinh chuỗi biển số mẫu (`PLATE_POOL`), `plate_confidence`, trường hợp `plate: null` hoặc `ocr_error` (timeout / độ tin cậy thấp) để test luồng fallback và fuzzy match. |
| `ESP32-P4` (chatbot ngoại tuyến + màn hình `2.8" MIPI`) | Stub chatbot trong `tools/uart-mock` và trường `nodes["esp32-p4"]` trong `tools/mqtt-simulator` | Mô phỏng trao đổi NDJSON `ctx`, `tool_req` (`GET_SLOTS`, `CHECK_CARD`, `GET_SESSION`), `tool_res` và báo cáo trạng thái online/offline trong `devices/heartbeat`. |
| `ESP32-S3` (MQTT Gateway trung tâm, 3 cổng UART) | `tools/mqtt-simulator` | Đóng vai trò MQTT client duy nhất publish `slots/state`, `gate/event`, `devices/heartbeat` và subscribe `gate/command` theo `contracts/mqtt-topics/`. |
| MQTT Server riêng | `startTestBroker()` (`aedes`) trong `tools/test-utils/index.ts` | Broker MQTT trong tiến trình phục vụ integration test mà không cần server ngoài. |
| Supabase (PostgreSQL + PostgREST) | `startTestSupabase()` trong `tools/test-utils/index.ts` và PGlite trong `pnpm contracts:verify-sql` | Mock REST API cho các bảng trong `contracts/database/0001_schema.sql` và kiểm chứng migration/RLS trên Postgres WASM. |

---

## 4. Cách chạy test & typecheck từng package

Tất cả các lệnh bên dưới chạy từ thư mục gốc `spot-telemetry/`:

| Package / Hạng mục | Lệnh chạy test | Lệnh kiểm tra kiểu / contract |
| :--- | :--- | :--- |
| Kiểm tra tổng hợp toàn repo | `pnpm check` (`typecheck` + `test` + `contracts:check`) | `pnpm typecheck` và `pnpm contracts:check` |
| Toàn bộ `contracts/` | `pnpm contracts:check` | `pnpm contracts:validate` và `pnpm contracts:verify-sql` |
| Toàn bộ workspace (tất cả package có script `test`) | `pnpm test` | `pnpm typecheck` |
| `@spot-telemetry/mqtt-simulator` | `pnpm --filter @spot-telemetry/mqtt-simulator test` | `pnpm --filter @spot-telemetry/mqtt-simulator typecheck` |
| `@spot-telemetry/mqtt-bridge` | `pnpm --filter @spot-telemetry/mqtt-bridge test` | `pnpm --filter @spot-telemetry/mqtt-bridge typecheck` |
| `@spot-telemetry/mcp-worker` | `pnpm --filter @spot-telemetry/mcp-worker test` | `pnpm --filter @spot-telemetry/mcp-worker typecheck` |
| `@spot-telemetry/parking-utils` | `node --test packages/parking-utils/test/index.test.ts` *(chưa có script `test` trong `package.json`)* | `pnpm --filter @spot-telemetry/parking-utils typecheck` |
| `@spot-telemetry/shared-types` | *(chỉ chứa khai báo type)* | `pnpm --filter @spot-telemetry/shared-types typecheck` |
| `@spot-telemetry/supabase-client` | *(chưa có bộ unit test riêng; được kiểm thử gián tiếp qua `mqtt-bridge` và `mcp-worker`)* | `pnpm --filter @spot-telemetry/supabase-client typecheck` |

### Kiểm tra nhanh bằng kịch bản UART mock

```bash
python tools/uart-mock/uart_mock.py --pair h7-s3 --scenario normal
# Hoặc chạy qua script root cho tất cả 3 cặp UART:
pnpm uart:mock
```

*(Chi tiết các cặp UART và kịch bản xem trong `tools/uart-mock/README.md`.)*

---

## 5. Giới hạn: Những mục KHÔNG thể kiểm thử khi không có phần cứng

Môi trường mock/simulator chỉ xác minh được **giao thức logic, JSON Schema, quy tắc nghiệp vụ DB và luồng tích hợp phần mềm**. Các hạng mục sau **không thể** kiểm thử nếu thiếu mạch thật và bắt buộc phải kiểm tra lại khi nhận board theo [`docs/hardware-bringup-checklist.md`](./hardware-bringup-checklist.md):

1. **Nguồn điện & độ ổn định phần cứng:** sụt áp gây `Brownout` trên `ESP32-CAM` khi bật đèn Flash, sụt áp khi Servo kéo tải, nhiễu nguồn khi chưa chung `GND`, và cầu phân áp `5V → 3.3V` trên chân `ECHO` của `HC-SR04`.
2. **Độ chính xác cảm biến vật lý & chống nhiễu:** ngưỡng phản xạ ánh sáng môi trường của 10 mắt IR, thời gian debounce trên `STM32H7`, độ trễ/nhiễu phản xạ của siêu âm `HC-SR04`, và khoảng cách/tốc độ đọc thẻ `RFID RC522`.
3. **Cơ khí & an toàn thanh chắn:** góc quay PWM `50Hz` của Servo (`OPEN`/`CLOSE`), thời gian giữ `hold_ms`, và phản ứng **chống kẹp** thực tế khi có xe dừng dưới thanh chắn.
4. **Chất lượng ảnh & OCR tại biên trên `ESP32-CAM`:** góc đặt camera, điều kiện thiếu sáng/chói sáng, độ nét biển số và tỷ lệ nhận dạng thực tế so với ngưỡng `plate_confidence`.
5. **Tài nguyên nhúng trên `ESP32-P4` (rev 1.0):** toolchain `ESP-IDF v5.5` đã build được (`firmware/esp32-p4-chatbot/`), nhưng chưa chạy trên board: tốc độ phản hồi thực tế của chatbot luật, và hiển thị trên màn hình `2.8" MIPI-DSI` (chưa khởi tạo driver). *Đã loại bỏ `cactus`: nó không có build cho ESP32 — xem `.work/research-p4-runtime.md`.*
6. **Tầng vật lý UART & sóng Wi-Fi:** lỗi sai lệch baud rate `115200 bps`, nối nhầm `TX`/`RX`, nhiễu dây dẫn dài giữa 4 board, độ ổn định RSSI Wi-Fi và cơ chế tự kết nối lại MQTT trên `ESP32-S3`.
7. **Tính năng Supabase thời gian thực & Storage thực tế:** mock PostgREST trong `tools/test-utils/index.ts` không chạy WebSocket Supabase Realtime, không kiểm tra RLS PostgreSQL thật trong lúc chạy bridge (RLS chỉ được xác minh tĩnh bằng `pnpm contracts:verify-sql`), và không lưu tệp ảnh thật lên bucket `plate-images`.

Khi có phần cứng thật, chuyển sang thực hiện lần lượt toàn bộ các bước kiểm chứng tại [`docs/hardware-bringup-checklist.md`](./hardware-bringup-checklist.md).
