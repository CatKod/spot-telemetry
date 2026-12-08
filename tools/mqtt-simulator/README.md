# MQTT Simulator (`@spot-telemetry/mqtt-simulator`)

Công cụ giả lập node `ESP32-S3` (MQTT Gateway trung tâm) phát và nhận bản tin MQTT đúng theo `contracts/mqtt-topics/`. Mục tiêu là cho phép phát triển và kiểm thử `services/mqtt-bridge`, `services/mcp-worker`, Web và Mobile ngay cả khi chưa có phần cứng thật.

---

## 1. Topic prefix mặc định & 4 topic

Tiền tố mặc định là `spot-telemetry`, cấu hình qua biến môi trường `MQTT_TOPIC_PREFIX`.

| Topic | Chiều | QoS (Contract) | Retain (Contract) | Mô tả | Schema |
| :--- | :--- | :---: | :---: | :--- | :--- |
| `{prefix}/slots/state` | MCU → Server | `1` | `true` | Trạng thái đủ 10 ô đỗ xe (`slot` `1..10`) | `contracts/mqtt-topics/slots.schema.json` |
| `{prefix}/gate/event` | MCU → Server | `1` | `false` | Sự kiện xe vào/ra tại cổng (`IN`/`OUT`, RFID, biển số OCR, hành động Servo) | `contracts/mqtt-topics/gate-event.schema.json` |
| `{prefix}/gate/command` | Server → MCU | `1` | `false` | Lệnh điều khiển cổng từ Web Admin / MCP (`OPEN_SERVO`, `CLOSE_SERVO`, `OVERRIDE_ALLOW`) | `contracts/mqtt-topics/gate-command.schema.json` |
| `{prefix}/devices/heartbeat` | MCU → Server | `0` | `true` | Trạng thái kết nối của 4 MCU (`esp32-s3`, `stm32h7`, `esp32-cam`, `esp32-p4`) | `contracts/mqtt-topics/heartbeat.schema.json` |

> **Ghi chú về triển khai hiện tại (`tools/mqtt-simulator/src/index.ts`):**
> - Khi `start()`, simulator tự subscribe `{prefix}/gate/command` (`QoS 1`), publish ngay 1 bản tin `{prefix}/slots/state` và 1 bản tin `{prefix}/devices/heartbeat`, sau đó duy trì timer heartbeat định kỳ.
> - Phương thức `publish()` nội bộ của simulator gửi với `{ qos: 1 }`; payload JSON tuân thủ tuyệt đối các schema trong `contracts/mqtt-topics/`.

---

## 2. Bảng biến môi trường

Entry point `tools/mqtt-simulator/src/main.ts` tự động nạp `.env` (qua `dotenv/config`) và đọc cấu hình bằng hàm `simulatorOptionsFromEnv()`:

| Biến môi trường | Bắt buộc | Giá trị mặc định | Mô tả |
| :--- | :---: | :--- | :--- |
| `MQTT_HOST` | Không | `127.0.0.1` | Địa chỉ host của MQTT Broker. |
| `MQTT_PORT` | Không | `1883` | Cổng TCP của MQTT Broker. |
| `MQTT_USER` | Không | *(rỗng / `undefined`)* | Tên đăng nhập MQTT Broker (bỏ qua nếu broker không yêu cầu xác thực). |
| `MQTT_PASS` | Không | *(rỗng / `undefined`)* | Mật khẩu MQTT Broker. |
| `MQTT_TOPIC_PREFIX` | Không | `spot-telemetry` | Tiền tố cho cả 4 topic MQTT. |
| `SIM_HEARTBEAT_MS` | Không | `10000` | Chu kỳ gửi `{prefix}/devices/heartbeat` (ms). |
| `SIM_SLOTS_MS` | Không | `0` | Chu kỳ gửi lặp lại `{prefix}/slots/state` (ms). `0` = tắt timer gửi lặp. |
| `SIM_SLOT_CHANGE_MS` | Không | `0` | Chu kỳ tự đảo ngẫu nhiên 1 ô đỗ rồi publish `{prefix}/slots/state` (ms). `0` = tắt. *(Lưu ý: không nên bật đồng thời với `SIM_SLOTS_MS` vì hai tùy chọn dùng chung một `slotsTimer`.)* |
| `SIM_CLIENT_ID` | Không | `esp32-s3-sim-<random>` | Mã định danh MQTT client dùng khi kết nối broker. |
| `SIM_SEED` | Không | `20261208` *(trong `MqttSimulator`)* | Hạt giống cho bộ sinh số ngẫu nhiên (RNG xorshift32), giúp tái lập kết quả test giống nhau giữa các lần chạy. |

---

## 3. Ví dụ lệnh chạy & output mẫu

### Chạy từ thư mục gốc repo

```bash
pnpm sim:mqtt
```

Chạy kèm thay đổi ô đỗ mỗi 5 giây và seed cố định (bash/zsh):

```bash
MQTT_HOST=127.0.0.1 MQTT_PORT=1883 SIM_SLOT_CHANGE_MS=5000 SIM_SEED=42 pnpm sim:mqtt
```

Trên Windows PowerShell:

```powershell
$env:MQTT_HOST="127.0.0.1"; $env:MQTT_PORT="1883"; $env:SIM_SLOT_CHANGE_MS="5000"; $env:SIM_SEED="42"; pnpm sim:mqtt
```

Chạy bộ test tích hợp của simulator (tự khởi chạy broker `aedes` cục bộ, không cần broker ngoài):

```bash
pnpm --filter @spot-telemetry/mqtt-simulator test
```

### Output mẫu trên terminal

```text
[sim] connected to mqtt://127.0.0.1:1883
[sim] subscribed spot-telemetry/gate/command
[sim] -> spot-telemetry/slots/state {"ts":1765180800,"free_count":10,"full":false,"slots":[{"slot":1,"occupied":false,"locked":false},{"slot":2,"occupied":false,"locked":false},{"slot":3,"occupied":false,"locked":false},{"slot":4,"occupied":false,"locked":false},{"slot":5,"occupied":false,"locked":false},{"slot":6,"occupied":false,"locked":false},{"slot":7,"occupied":false,"locked":false},{"slot":8,"occupied":false,"locked":false},{"slot":9,"occupied":false,"locked":false},{"slot":10,"occupied":false,"locked":false}]}
[sim] -> spot-telemetry/devices/heartbeat {"ts":1765180800,"gateway_rssi":-58,"nodes":{"esp32-s3":{"online":true,"uptime_sec":0,"last_error":null},"stm32h7":{"online":true,"uptime_sec":0,"last_error":null},"esp32-cam":{"online":true,"uptime_sec":0,"last_error":null},"esp32-p4":{"online":true,"uptime_sec":0,"last_error":null}}}
[sim] dang chay. Topic prefix: spot-telemetry. Ctrl+C de dung.
```

### Payload JSON mẫu của `{prefix}/slots/state` (đúng `contracts/mqtt-topics/slots.schema.json`)

```json
{
  "ts": 1765180800,
  "free_count": 8,
  "full": false,
  "slots": [
    { "slot": 1, "occupied": false, "locked": false },
    { "slot": 2, "occupied": false, "locked": false },
    { "slot": 3, "occupied": true, "locked": false },
    { "slot": 4, "occupied": false, "locked": false },
    { "slot": 5, "occupied": false, "locked": false },
    { "slot": 6, "occupied": false, "locked": false },
    { "slot": 7, "occupied": true, "locked": false },
    { "slot": 8, "occupied": false, "locked": false },
    { "slot": 9, "occupied": false, "locked": false },
    { "slot": 10, "occupied": false, "locked": false }
  ]
}
```

---

## 4. Dùng như thư viện trong test

Package xuất lớp `MqttSimulator` và hàm `simulatorOptionsFromEnv` từ `tools/mqtt-simulator/src/index.ts`. Kết hợp với `startTestBroker()` trong `tools/test-utils/index.ts` để viết test không cần broker ngoài:

```ts
import { test, before, after } from 'node:test';
import assert from 'node:assert/strict';
import { startTestBroker, type TestBroker } from '../../test-utils/index.ts';
import { MqttSimulator } from '@spot-telemetry/mqtt-simulator';

let broker: TestBroker;

before(async () => {
  broker = await startTestBroker();
});

after(async () => {
  await broker.close();
});

test('giả lập đổi trạng thái ô đỗ và bắn sự kiện cổng', async () => {
  const receivedCommands: unknown[] = [];

  const sim = new MqttSimulator(
    {
      host: broker.host,
      port: broker.port,
      topicPrefix: 'spot-telemetry',
      heartbeatIntervalMs: 60_000,
      seed: 20261208,
    },
    {
      onCommand: (cmd) => receivedCommands.push(cmd),
    }
  );

  await sim.start();

  // Cập nhật cụ thể ô 3 và ô 7 có xe rồi publish
  sim.setSlot(3, true);
  sim.setSlot(7, true);
  sim.publishSlots();

  const slotsPayload = sim.buildSlotsPayload();
  assert.equal(slotsPayload.free_count, 8);
  assert.equal(slotsPayload.full, false);

  // Phát sự kiện xe vào cổng
  const eventPayload = sim.publishGateEvent({
    direction: 'IN',
    rfidUid: 'A1B2C3D4',
    plate: '51A12345',
    actionTaken: 'OPENED_AUTO',
    sessionId: null,
  });
  assert.equal(eventPayload.direction, 'IN');

  await sim.stop();
});
```

Các phương thức chính của `MqttSimulator`:

- `start(): Promise<void>` — kết nối MQTT broker, subscribe `{prefix}/gate/command`, publish `slots/state` và `devices/heartbeat` ban đầu, bật timer.
- `stop(): Promise<void>` — hủy toàn bộ timer và đóng kết nối MQTT.
- `setSlot(slotNumber: number, occupied: boolean): void` — đặt trạng thái cho ô `1..10` (ném `RangeError` nếu ngoài khoảng).
- `toggleRandomSlot(): void` — đảo trạng thái 1 ô ngẫu nhiên theo RNG có seed.
- `buildSlotsPayload(): SlotsStatePayload` / `publishSlots(): void` — tạo và gửi payload `slots/state`.
- `buildHeartbeatPayload(): DeviceHeartbeatPayload` / `publishHeartbeat(): void` — tạo và gửi payload `devices/heartbeat`.
- `publishGateEvent(options): GateEventPayload` — gửi sự kiện `gate/event` (hỗ trợ cả `plate: null` hoặc `rfidUid: ''` để kiểm thử các ca fallback).
