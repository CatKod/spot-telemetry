# Module: `firmware/stm32h7`

- **Phạm vi sở hữu (AI-1):** Toàn bộ code nhúng cho STM32H7.
- **Toolchain / Build system:** **CMake** (STM32Cube / ARM GCC toolchain, build qua `CMakeLists.txt`).
- **Contract tham chiếu:** `../../contracts/uart-protocol/README.md` (mục `STM32H7 ↔ ESP32-S3`).
- **Nhiệm vụ chính:**
  1. Đọc 10 kênh hồng ngoại (2 bộ cảm biến dò line 5 IR) + debounce chống nhiễu.
  2. Đọc cảm biến siêu âm trước thanh chắn, gửi `gate_trigger` qua UART cho `ESP32-S3`.
  3. Đọc module RFID, gửi `rfid` qua UART.
  4. Điều khiển Servo đóng/mở thanh chắn (kèm chống kẹp bằng siêu âm) & Relay đèn trợ sáng (nếu dùng).
  5. Hiển thị trạng thái 10 ô / thông báo cổng lên màn hình **3.5" TFT**.
