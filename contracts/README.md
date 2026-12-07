# Contracts (Single Source of Truth)

Thư mục này chứa toàn bộ chuẩn giao tiếp dùng chung giữa các luồng phần cứng, backend, AI và giao diện.

> **Quy tắc cho Parallel AI Development:**
> Trong giai đoạn nhiều AI code song song các module (`firmware/*`, `services/*`, `apps/*`), thư mục `contracts/` là **READ-ONLY**. Mọi thay đổi ở đây phải được thống nhất trước ở bước kiến trúc hoặc cập nhật tập trung rồi thông báo lại cho các luồng.

## Danh sách Contracts
1. `database/schema.sql`: Cấu trúc bảng PostgreSQL trên Supabase, enum, index và cấu hình Realtime.
2. `mqtt-topics/`: Danh sách MQTT topic và JSON Schema payload giữa `ESP32-S3` ↔ `MQTT Server` ↔ `services/mqtt-bridge`.
3. `uart-protocol/`: Định dạng khung bản tin UART giữa 4 MCU (`STM32H7`, `ESP32-CAM`, `ESP32-S3`, `ESP32-P4`).
4. `mcp-tools/`: Định nghĩa tool input/output cho `services/mcp-worker` trên Cloudflare Worker.
