# Module: `firmware/esp32-s3-gateway`

- **Phạm vi sở hữu (AI-3):** MQTT Gateway trung tâm duy nhất của hệ thống phần cứng.
- **Toolchain / Framework:** **ESP-IDF** (phiên bản tiêu chuẩn, hỗ trợ v5.5 / v6.0).
- **Contract tham chiếu:**
  - `../../contracts/uart-protocol/README.md`
  - `../../contracts/mqtt-topics/`
- **Nhiệm vụ chính:**
  1. Kết nối Wi-Fi và MQTT Server riêng (đọc cấu hình từ env/build flags, không hardcode secret).
  2. Giao tiếp 3 cổng UART với `STM32H7`, `ESP32-CAM`, và `ESP32-P4`.
  3. Điều phối luồng cổng: khi `STM32H7` báo quẹt thẻ `rfid` -> gửi `capture` sang `ESP32-CAM` -> ghép với `rfid` (hoặc fallback RFID nếu CAM lỗi/timeout) -> gửi lệnh Servo xuống `STM32H7` và publish `{prefix}/gate/event`.
  4. Publish `{prefix}/slots/state` và `{prefix}/devices/heartbeat`.
  5. Subscribe `{prefix}/gate/command` để chuyển lệnh mở/đóng Servo từ Web Admin xuống `STM32H7`.
  6. Bơm JSON ngữ cảnh (`ctx`) định kỳ qua UART sang `ESP32-P4`.
