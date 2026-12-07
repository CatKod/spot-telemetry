# Service: `services/mqtt-bridge`

- **Phạm vi sở hữu (AI-5):** Bridge trung gian kết nối MQTT Server riêng ↔ Supabase.
- **Contract tham chiếu:**
  - `../../contracts/mqtt-topics/`
  - `../../contracts/database/schema.sql`
- **Nhiệm vụ chính:**
  1. Đọc cấu hình từ `.env` (`MQTT_HOST`, `MQTT_PORT`, `MQTT_USER`, `MQTT_PASS`, `MQTT_TOPIC_PREFIX`, `SUPABASE_URL`, `SUPABASE_SERVICE_ROLE_KEY`).
  2. Subscribe `{prefix}/slots/state`, `{prefix}/gate/event`, `{prefix}/devices/heartbeat` để đồng bộ vào Supabase.
  3. Xử lý đối chiếu biển số ra/vào bằng `@spot-telemetry/parking-utils` (`isPlateFuzzyMatch`), tạo/đóng `parking_sessions` và ghi `gate_events`.
  4. Lắng nghe lệnh mở/đóng Servo từ Web Admin (qua Supabase Realtime hoặc HTTP endpoint) và publish sang `{prefix}/gate/command`.
