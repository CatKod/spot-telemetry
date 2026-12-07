# Tool: `tools/mqtt-simulator`

- **Mục đích:** Giả lập `ESP32-S3` bắn bản tin lên MQTT Server riêng theo đúng `../../contracts/mqtt-topics/` để các AI code `mqtt-bridge`, `web-user`, `web-admin`, `mobile` test được ngay mà không cần chờ phần cứng thật.
- **Kịch bản giả lập:**
  1. Thay đổi trạng thái ngẫu nhiên 10 ô đỗ (`{prefix}/slots/state`).
  2. Bắn sự kiện xe vào/ra (`{prefix}/gate/event`) bao gồm cả case biển số mờ/lệch để test hàng đợi Fallback.
  3. Bắn `heartbeat` định kỳ 10s cho 4 MCU (`{prefix}/devices/heartbeat`).
  4. Lắng nghe `{prefix}/gate/command` và in log khi Admin bấm mở/đóng Servo.
