# MQTT Topics Contract

Tien to topic cau hinh qua bien moi truong `MQTT_TOPIC_PREFIX` (mac dinh: `spot-telemetry`).
Chi duy nhat `ESP32-S3` ket noi voi MQTT Server rieng.

## Danh sach Topics

| Topic | Chieu | QoS | Retain | Mo ta | Schema |
| :--- | :--- | :--- | :--- | :--- | :--- |
| `{prefix}/slots/state` | MCU → Server | 1 | `true` | Trang thai 10 o do, gui moi khi co thay doi. | [`slots.schema.json`](./slots.schema.json) |
| `{prefix}/gate/event` | MCU → Server | 1 | `false` | Su kien xe vao/ra tai cong (RFID + bien so OCR + hanh dong Servo). | [`gate-event.schema.json`](./gate-event.schema.json) |
| `{prefix}/gate/command` | Server → MCU | 1 | `false` | Lenh tu Web Admin / MCP (mo/dong Servo, override fallback). | [`gate-command.schema.json`](./gate-command.schema.json) |
| `{prefix}/devices/heartbeat` | MCU → Server | 0 | `true` | Trang thai ket noi cua 4 MCU, moi 10–15 giay. | [`heartbeat.schema.json`](./heartbeat.schema.json) |

## Quy tac bat buoc

1. **Payload luon la JSON object**, khong bao gio la array hay string thuần.
2. **Moi field co `ts`** la Unix timestamp (giay) — server dung de tinh do tre.
3. **Dung `null` de biet "chua co du lieu"**, khong dung string rong. Rieng `rfid_uid` trong `gate/event` dung `""` khi khong doc duoc the.
4. **`action_taken`** trong `gate/event` phai khop voi `check` constraint cua `gate_events.action_taken` trong DB.
5. **Danh sach `slots` luon dung 10 phan tu** — khong rut gon theo trang thai.
6. **Tu khoa `nodes` trong heartbeat** phai dung dung ten enum `device_node_id` cua DB: `esp32-s3`, `stm32h7`, `esp32-cam`, `esp32-p4`.

## Luong chuan hoa

```mermaid
sequenceDiagram
    participant H7 as STM32H7
    participant S3 as ESP32-S3
    participant M as MQTT Server
    participant B as mqtt-bridge
    participant D as Supabase

    H7->>S3: UART {"type":"slots","mask":"1010011000","free":6}
    S3->>M: publish {prefix}/slots/state
    M->>B: deliver
    B->>D: upsert parking_slots
    D-->>B: Realtime
    D-->>Web/App: Realtime subscription
```

## Xac thuc schema

```bash
# Moi schema deu la JSON Schema draft 2020-12 hop le
node tools/validate-contracts.mjs
```
