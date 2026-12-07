# UART Protocol Contract (4 MCUs)

Giao tiếp giữa 4 MCU sử dụng **NDJSON** (Newline-Delimited JSON, kết thúc bằng `\n`) ở tốc độ mặc định `115200 bps` để dễ debug trên cả STM32 và ESP32.

## 1. STM32H7 ↔ ESP32-S3
* **STM32H7 → ESP32-S3 (Cập nhật 10 ô IR):**
  ```json
  {"type":"slots","mask":"1010011000","free":6}
  ```
* **STM32H7 → ESP32-S3 (Siêu âm phát hiện xe tại cổng):**
  ```json
  {"type":"gate_trigger","present":true}
  ```
* **STM32H7 → ESP32-S3 (Quẹt thẻ RFID):**
  ```json
  {"type":"rfid","uid":"A1B2C3D4","dir":"IN"}
  ```
* **ESP32-S3 → STM32H7 (Điều khiển Servo & Màn 3.5" TFT):**
  ```json
  {"type":"cmd","servo":"OPEN","tft_msg":"WELCOME 51A-12345"}
  ```

## 2. ESP32-S3 ↔ ESP32-CAM
* **ESP32-S3 → ESP32-CAM (Yêu cầu chụp & OCR khi siêu âm báo có xe):**
  ```json
  {"type":"capture","req_id":"req_001"}
  ```
* **ESP32-CAM → ESP32-S3 (Trả kết quả biển số):**
  ```json
  {"type":"ocr_result","req_id":"req_001","plate":"51A12345","conf":0.91}
  ```

## 3. ESP32-S3 ↔ ESP32-P4 (Chatbot `cactus`)
* **ESP32-S3 → ESP32-P4 (Context Injection — cập nhật số liệu thực tế):**
  ```json
  {"type":"ctx","free":4,"occupied":[1,2,3,5,6,7],"gate":"CLOSED"}
  ```
* **ESP32-P4 → ESP32-S3 (Optional Tool Routing nếu chatbot gọi công cụ động):**
  ```json
  {"type":"tool_req","tool":"GET_SLOTS"}
  ```
