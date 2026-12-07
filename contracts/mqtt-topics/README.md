# MQTT Topics Contract

Tiền tố topic cấu hình qua biến môi trường `MQTT_TOPIC_PREFIX` (mặc định: `spot-telemetry`).
Chỉ duy nhất `ESP32-S3` kết nối với MQTT Server riêng.

## Danh sách Topics

| Topic | Chiều | QoS | Retain | Mô tả |
| :--- | :--- | :--- | :--- | :--- |
| `{prefix}/slots/state` | MCU → Server | 1 | `true` | Trạng thái 10 ô đỗ (bitmask/mảng 10 phần tử) gửi mỗi khi có thay đổi. |
| `{prefix}/gate/event` | MCU → Server | 1 | `false` | Sự kiện xe vào/ra tại cổng (RFID + biển số OCR + hành động Servo). |
| `{prefix}/gate/command` | Server → MCU | 1 | `false` | Lệnh từ Web Admin (mở/đóng Servo thủ công, override fallback). |
| `{prefix}/devices/heartbeat` | MCU → Server | 0 | `true` | Trạng thái kết nối của `esp32-s3`, `stm32h7`, `esp32-cam`, `esp32-p4` (mỗi 10–15s). |
