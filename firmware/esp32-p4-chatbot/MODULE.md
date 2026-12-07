# Module: `firmware/esp32-p4-chatbot`

- **Phạm vi sở hữu (AI-4):** Embedded Chatbot chạy offline trên ESP32-P4 + màn hình 2.7" MIPI.
- **Toolchain / Framework:** **ESP-IDF v5.5** *(bắt buộc do chip ESP32-P4 là bản **rev 1.0**, không dùng bản v6.0+)*.
- **Repo kỹ thuật tham khảo:** `D:\GitHub\cactus` (model siêu nhỏ ~50MB, tối ưu ~28MB).
- **Contract tham chiếu:** `../../contracts/uart-protocol/README.md` (mục `ESP32-S3 ↔ ESP32-P4`).
- **Nhiệm vụ chính:**
  1. Tích hợp runtime chatbot từ `cactus` và driver hiển thị lên màn hình **2.7" MIPI**.
  2. Nhận bản tin `ctx` qua UART từ `ESP32-S3` và chèn vào System Prompt (Context Injection) để trả lời số chỗ trống/trạng thái bãi xe thực tế mà không cần Internet.
  3. (Mở rộng) Hỗ trợ bắt tag `[CMD:...]` để gửi `tool_req` qua UART sang `ESP32-S3`.
