# Module: `firmware/esp32-cam`

- **Phạm vi sở hữu (AI-2):** Toàn bộ code chụp ảnh và Edge AI OCR biển số trên ESP32-CAM.
- **Toolchain / Framework:** **ESP-IDF v5.5.3**, target `esp32` (ESP32 classic).
- **Contract tham chiếu:** `../../contracts/uart-protocol/README.md` (mục `ESP32-S3 ↔ ESP32-CAM`).
- **Nhiệm vụ chính:**
  1. Chờ lệnh `capture` qua UART1 / ESP-NOW (khi có lượt quẹt thẻ RFID tại cổng).
  2. Chụp ảnh biển số, chạy nhận diện ký tự biển số (Edge AI / OCR).
  3. Trả về `ocr_result` (chuỗi biển số + độ tin cậy) cho `ESP32-S3`.

## Cấu trúc

| File | Vai trò |
| :--- | :--- |
| `main/cam_core.c` | Logic thuần: đánh giá kết quả OCR, chuẩn hoá biển số, build/parse frame NDJSON. **Test host.** |
| `main/cam_link.c` | UART1 (GPIO14/15) + ESP-NOW tới ESP32-S3. Học MAC của S3 từ frame đầu tiên. |
| `main/cam_port_capture.c` | Driver `espressif/esp32-camera`, OV2640 JPEG QVGA, flash LED GPIO4. |
| `main/cam_port_ocr.c` | **Stub** — chưa có engine OCR (xem dưới). |
| `main/app_cam.c` | Vòng lặp: `capture` → chụp → OCR → trả `ocr_result` / `ocr_error`. |

## Trạng thái OCR — chưa có engine

`cam_port_ocr_read()` hiện **luôn trả `false`**. Lý do:

- Không có model ALPR nào được phát hành cho ESP32 classic (240 MHz, 4 MB PSRAM).
  `esp-dl` không kèm model biển số.
- Tự train + lượng tử hoá một model đủ đọc biển số Việt Nam là hạng mục riêng.

Hệ quả **có chủ đích**: mỗi `capture` sinh frame `ocr_error`
(`error: "ocr_engine_unavailable"`), S3 rơi vào nhánh fallback — mở cổng bằng
RFID, `plate_verified = false`, cảnh báo lên Web Admin. Đúng như
`contracts/uart-protocol/README.md` mục 5.

Đoán bừa nguy hiểm hơn không đọc được: một biển số sai có thể mở cổng cho xe
không tồn tại.

Khi có engine thật, chỉ cần thay thân hàm `cam_port_ocr_read()`.

## Build

```powershell
. .\tools\idf-env.ps1
idf -C firmware/esp32-cam set-target esp32
idf -C firmware/esp32-cam build
```

Kết quả: `build/esp32-cam.bin` ~817 KB, 47% partition trống.

## Nạp firmware

> **Ghi chú phần cứng thực tế (`ESP32-CAM` của dự án):**
> Board `ESP32-CAM` này **không thể nạp tự động** như các dòng ESP32 khác — khi nạp qua đế USB phải thao tác thủ công đúng trình tự các nút **`GPIO0`**, **`RST` trên đế nạp** và **`RST` trên chip**.
> **Hiện tại `ESP32-CAM` đã được nạp sẵn firmware hỗ trợ cập nhật qua Wi-Fi (OTA)** (`edge_ai/cam_stream_ota`), vì vậy **từ nay về sau hãy ưu tiên build ra file `.bin` và nạp qua OTA** thay vì nạp dây qua đế USB.

Board AI-Thinker không có USB; cần đế `ESP32-CAM-MB` (USB-UART qua GPIO1/GPIO3) nếu nạp dây lần đầu.

```powershell
idf -C firmware/esp32-cam -p COM<n> flash monitor
```

Nạp xong **rút GPIO0 khỏi GND** rồi reset để chạy app (không vào bootloader).

## Cấu hình

`idf.py menuconfig` → `Spot telemetry ESP32-CAM`:

- `CAM_ESPNOW_CHANNEL` (mặc định 1) — **phải trùng kênh Wi-Fi của ESP32-S3**.
  S3 in ra `ESP-NOW tren kenh N` lúc boot; đặt cùng số ở đây.
- `CAM_UART_FALLBACK` — gửi/nhận thêm qua UART1 khi có dây.

## Chưa kiểm chứng trên phần cứng

- **Chưa nạp lên board nào.** Toàn bộ kiểm chứng là build + test host.
- Cần xác nhận khi có board: board có PSRAM hay không (code tự dò qua
  `heap_caps_get_total_size(MALLOC_CAP_SPIRAM)`), chất lượng ảnh QVGA ở 45 cm,
  và brownout khi bật flash LED + Wi-Fi TX (đã hạ TX xuống 13 dBm).

## Test

```powershell
node tools/test-firmware.mjs
```

`firmware/test/test_cam_p4.c` phủ `cam_evaluate`, `cam_build_*`, `cam_parse_capture`.
