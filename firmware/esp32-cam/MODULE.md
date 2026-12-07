# Module: `firmware/esp32-cam`

- **Phạm vi sở hữu (AI-2):** Toàn bộ code chụp ảnh và Edge AI OCR biển số trên ESP32-CAM.
- **Toolchain / Framework:** **ESP-IDF** (phiên bản tiêu chuẩn, hỗ trợ v5.5 / v6.0).
- **Contract tham chiếu:** `../../contracts/uart-protocol/README.md` (mục `ESP32-S3 ↔ ESP32-CAM`).
- **Nhiệm vụ chính:**
  1. Chờ lệnh `capture` qua UART (chỉ hoạt động khi siêu âm xác nhận có xe đến).
  2. Chụp ảnh biển số, chạy nhận diện ký tự biển số (Edge AI / OCR).
  3. Trả về `ocr_result` (chuỗi biển số + độ tin cậy) qua UART cho `ESP32-S3`.
