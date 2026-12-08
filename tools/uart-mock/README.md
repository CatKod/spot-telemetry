# UART Mock 4-MCU (`tools/uart-mock`)

Công cụ Python giả lập 3 cặp giao tiếp **UART NDJSON** ở tốc độ `115200 bps` (`8N1`, mỗi bản tin là một dòng JSON kết thúc bằng `\n` — LF, không dùng `\r\n`) giữa 4 MCU của `spot-telemetry`, bám theo `contracts/uart-protocol/`.

---

## 1. Mục đích

- Cho phép kiểm thử độc lập từng luồng giao tiếp UART giữa `STM32H7`, `ESP32-S3`, `ESP32-CAM` và `ESP32-P4` trước khi ghép 4 mạch thật với nhau.
- Xác minh chuỗi frame NDJSON trong các kịch bản chuẩn và kịch bản lỗi (bãi đầy, lệch biển số, camera quá hạn chờ) tuân thủ đúng 4 JSON Schema trong `contracts/uart-protocol/*.schema.json`.
- Làm kịch bản chuẩn để đối chiếu khi bring-up từng board thật qua bộ chuyển USB-UART `3.3V`.

---

## 2. Bảng 3 cặp UART & schema áp dụng

| Tham số `--pair` | Quan hệ MCU | Cổng UART tham chiếu (`contracts/uart-protocol/README.md`) | Schema áp dụng | Các loại frame (`type`) |
| :--- | :--- | :--- | :--- | :--- |
| `h7-s3` | `STM32H7` ↔ `ESP32-S3` | `UART3` | `contracts/uart-protocol/h7-to-s3.schema.json` (H7 → S3)<br>`contracts/uart-protocol/s3-to-h7.schema.json` (S3 → H7) | H7 → S3: `slots`, `gate_trigger`, `rfid`, `heartbeat`<br>S3 → H7: `cmd`, `heartbeat_ack` |
| `s3-cam` | `ESP32-S3` ↔ `ESP32-CAM` | `UART1` | `contracts/uart-protocol/s3-cam.schema.json` | S3 → CAM: `capture`<br>CAM → S3: `ocr_result`, `ocr_error` |
| `s3-p4` | `ESP32-S3` ↔ `ESP32-P4` | `UART2` | `contracts/uart-protocol/s3-p4.schema.json` | S3 → P4: `ctx`, `tool_res`<br>P4 → S3: `tool_req` |

Quy tắc chung từ `contracts/uart-protocol/README.md`:

- Mọi frame bắt buộc có trường `type`, là 1 dòng JSON đơn kết thúc bằng `\n`.
- `uid` của thẻ RFID là chuỗi hex 4–16 ký tự (so sánh không phân biệt hoa thường) hoặc `""` khi không đọc được thẻ.
- `ESP32-CAM` phải echo đúng `req_id` trong mọi phản hồi `ocr_result` / `ocr_error`.
- `ESP32-S3` chỉ gửi 1 frame `capture` cho mỗi `gate_trigger` có `present: true`.
- `ESP32-P4` không kết nối Supabase trực tiếp; mọi dữ liệu động phải qua `ctx` hoặc cặp `tool_req` / `tool_res` với `ESP32-S3`.

---

## 3. Cách chạy

Lệnh chạy chuẩn theo cặp UART và kịch bản:

```bash
python tools/uart-mock/uart_mock.py --pair h7-s3 --scenario normal
```

Một số ví dụ khác được hỗ trợ trực tiếp bởi `tools/uart-mock/uart_mock.py`:

```bash
# Chạy kịch bản camera_timeout trên nhánh S3 <-> CAM
python tools/uart-mock/uart_mock.py --pair s3-cam --scenario camera_timeout

# Chạy kịch bản mismatch trên tất cả 3 cặp UART
python tools/uart-mock/uart_mock.py --all-pairs --scenario mismatch

# Chạy kịch bản normal trên cả 3 cặp qua script root
pnpm uart:mock
```

Các tham số CLI của `tools/uart-mock/uart_mock.py`:

| Tham số | Giá trị hợp lệ / Kiểu | Mặc định | Mô tả |
| :--- | :--- | :--- | :--- |
| `--pair` | `h7-s3`, `s3-cam`, `s3-p4` | `h7-s3` | Chọn 1 cặp UART cần chạy. |
| `--all-pairs` | cờ boolean | `false` | Chạy kịch bản trên cả 3 cặp UART. |
| `--scenario` | `normal`, `full`, `mismatch`, `camera_timeout`, `no_vehicle` | `normal` | Chọn kịch bản mô phỏng luồng sự kiện. |
| `--delay-ms` | số nguyên (ms) | `0` | Độ trễ nghỉ giữa các frame (`0` = xuất ngay). |
| `--no-validate` | cờ boolean | `false` | Bỏ qua bước kiểm tra JSON Schema bằng `jsonschema`. |

> **Lưu ý về kiểm tra schema trong Python:** `tools/uart-mock/uart_mock.py` tự động dùng thư viện `jsonschema` (`Draft202012Validator`) nếu đã cài trong môi trường Python để kiểm chứng từng frame theo đúng chiều gửi (`from -> to`). Nếu môi trường chưa cài `jsonschema`, script vẫn chạy và in cảnh báo bỏ qua validation.

---

## 4. Mô tả luồng các kịch bản mẫu

### 4.1. Kịch bản `normal` (Xe vào hợp lệ)

1. **Khởi tạo & trạng thái bãi:** `STM32H7` gửi `heartbeat` và `slots` (`mask` 10 bit `'0'`, `free: 10`) sang `ESP32-S3`.
2. **Phát hiện xe tại cổng:** `STM32H7` gửi `gate_trigger` với `present: true` (kèm `distance_cm`).
3. **Chụp & OCR biển số:** `ESP32-S3` gửi đúng 1 frame `capture` kèm `req_id` duy nhất (`req_001`) sang `ESP32-CAM`. `ESP32-CAM` trả `ocr_result` echo đúng `req_id`, kèm `plate` hợp lệ và `conf` cao (`0.91`).
4. **Quẹt thẻ RFID:** `STM32H7` gửi frame `rfid` với `uid` hợp lệ (`A1B2C3D4`) và `dir: "IN"`.
5. **Mở cổng & hiển thị TFT:** `ESP32-S3` gửi frame `cmd` xuống `STM32H7` với `servo: "OPEN"`, `tft_msg`, `tft_color: "GREEN"`, `hold_ms` chống kẹp và `cmd_id`.
6. **Bơm ngữ cảnh & truy vấn động sang `ESP32-P4`:** `ESP32-S3` gửi `ctx` (cập nhật `free: 9`, `occupied: [1]`, `gate: "OPEN"`, `ts`) sang `ESP32-P4`. `ESP32-P4` gửi `tool_req` (`tool: "GET_SLOTS"`, `req_id: "t_001"`) và nhận lại `tool_res` (`ok: true`) từ `ESP32-S3`.
7. **Duy trì sống:** `STM32H7` tiếp tục gửi `heartbeat` định kỳ sang `ESP32-S3`.

### 4.2. Kịch bản `full` (Bãi đã đầy 10/10 ô)

1. **Bãi đầy:** `STM32H7` gửi frame `slots` với `mask: "1111111111"` và `free: 0` sang `ESP32-S3`.
2. **Xe mới tiến vào cổng:** `STM32H7` gửi `gate_trigger` (`present: true`).
3. **Chụp ảnh & quẹt thẻ:** `ESP32-S3` gửi `capture` sang `ESP32-CAM` và nhận `ocr_result`; `STM32H7` gửi `rfid` với `dir: "IN"`.
4. **Từ chối mở thanh chắn:** Do bãi không còn chỗ trống, `ESP32-S3` **không** gửi `servo: "OPEN"` mà gửi `cmd` với `servo: "CLOSE"`, thông điệp báo bãi đầy (`tft_msg: "BAI DA DAY"`), `tft_color: "RED"` và `cmd_id` (tầng MQTT ghi nhận `DENIED_FULL`).

### 4.3. Kịch bản `mismatch` (Biển số OCR lệch nhiều hơn 1 ký tự)

1. **Xe tiến tới cổng:** `STM32H7` gửi `gate_trigger` (`present: true`) sang `ESP32-S3`.
2. **Đọc biển số lệch:** `ESP32-S3` gửi `capture` sang `ESP32-CAM`; `ESP32-CAM` trả `ocr_result` với biển số sai khác nhiều hơn 1 ký tự Levenshtein so với biển số đăng ký/phiên đang gửi (không đạt ngưỡng fuzzy match Levenshtein `≤ 1`).
3. **Quẹt thẻ RFID:** `STM32H7` gửi `rfid` với `uid` tương ứng.
4. **Chặn tự động mở & chờ quản trị viên:** `ESP32-S3` **không** tự động mở thanh chắn; gửi `cmd` với `servo: "HOLD"`, `tft_color: "YELLOW"` và thông điệp cảnh báo lệch biển số (`tft_msg: "LECH BIEN SO - CAN ADMIN"`). Quản trị viên cần xác nhận mở cổng qua lệnh MQTT `OVERRIDE_ALLOW` hoặc quẹt thẻ Master tại mô hình.

### 4.4. Kịch bản `camera_timeout` (ESP32-CAM quá hạn chờ)

1. **Xe tới cổng:** `STM32H7` gửi `gate_trigger` (`present: true`) sang `ESP32-S3`.
2. **Gửi yêu cầu chụp:** `ESP32-S3` gửi frame `capture` với `req_id` sang `ESP32-CAM`.
3. **CAM báo timeout:** `ESP32-CAM` trả `ocr_error` echo đúng `req_id`, kèm `error: "ocr_timeout"` và `timeout: true`.
4. **Quẹt thẻ RFID & kích hoạt fallback:** `STM32H7` gửi `rfid` với `uid` hợp lệ. Theo quy tắc fallback trong `contracts/uart-protocol/README.md`, cổng vẫn mở dựa trên thẻ RFID: `ESP32-S3` gửi `cmd` với `servo: "OPEN"`, `tft_msg: "RFID ONLY - UNVERIFIED"`, `tft_color: "YELLOW"` và `hold_ms`, đồng thời tầng MQTT đánh dấu `plate_verified = false` để cảnh báo lên Web Admin.

*(Ngoài 4 kịch bản chính trên, `tools/uart-mock/uart_mock.py` còn có kịch bản phụ `no_vehicle` mô phỏng `gate_trigger` với `present: false` và `ocr_error` với `error: "no_plate_detected"`.)*

---

## 5. Giới hạn của mock & đối chiếu phần cứng thật

`tools/uart-mock` chỉ mô phỏng logic giao thức NDJSON ở mức phần mềm. **Đường truyền UART thật** (USB-UART `3.3V`, dây dẫn vật lý `TX`/`RX`/`GND` giữa 4 mạch, hoặc truyền dẫn RS-485 nếu có mở rộng phần cứng) **chưa được kiểm thử** bằng công cụ này — bao gồm sai lệch tốc độ baud `115200 bps`, nhiễu điện từ, đứt khung byte, tràn bộ đệm DMA/FIFO trên MCU và sụt áp khi các ngoại vi cùng hoạt động.

Khi có board thật, bắt buộc thực hiện kiểm chứng đường truyền vật lý và đối chiếu frame NDJSON theo [`docs/hardware-bringup-checklist.md`](../../docs/hardware-bringup-checklist.md).
