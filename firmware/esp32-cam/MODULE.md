# Module: `firmware/esp32-cam`

- **Phạm vi sở hữu:** Toàn bộ code chụp ảnh + Edge AI OCR biển số + Wi-Fi OTA trên ESP32-CAM.
- **Toolchain / Framework:** **ESP-IDF v5.5.3**, target `esp32` (ESP32-D0WD-V3, AI-Thinker).
- **Contract tham chiếu:** `contracts/uart-protocol/s3-cam.schema.json` (NDJSON qua UART1/ESP-NOW).
- **Nhiệm vụ chính:**
  1. Chờ lệnh `capture` qua ESP-NOW / UART1 (khi có lượt quẹt thẻ RFID tại cổng).
  2. Chạy pipeline **2-Pass Adaptive OCR** (`SpotLPR-V3` INT8) để đọc biển số.
  3. Trả `ocr_result` (biển số + confidence) hoặc `ocr_error` cho `ESP32-S3`.
  4. Cung cấp **Wi-Fi OTA** (`POST /ota`) + debug online (`GET /health`, `/logs`, `/ocr`)
     vì board này không có auto-flash qua USB.

## Cấu trúc

| File | Vai trò |
| :--- | :--- |
| `main/cam_core.c` | Logic thuần: đánh giá kết quả OCR, chuẩn hoá biển số, build/parse frame NDJSON. **Test host.** |
| `main/cam_health.c` | Định dạng JSON sức khoẻ node (verdict, reset reason, PSRAM, heap). **Test host.** |
| `main/cam_link.c` | UART1 (GPIO14 TX / GPIO15 RX) + ESP-NOW tới ESP32-S3. Học MAC của S3 từ frame đầu tiên. |
| `main/cam_wifi.c` | Wi-Fi STA (cùng AP với S3 → cùng kênh ESP-NOW + IP cho OTA) và SoftAP dự phòng (APSTA). |
| `main/cam_port_capture.c` | Adapter `espressif/esp32-camera`: OV2640 JPEG, PWDN power-cycle 3 lần, flash GPIO4. |
| `main/cam_port_ocr.c` | **2-Pass Flash-Retry**: Pass 1 không flash → Pass 2 flash nếu `conf < 0.75`. |
| `main/cam_ocr_engine.cpp` | Engine `SpotLPR-V3` INT8 (TFLite Micro), arena 108 KB INTERNAL_DRAM, task Core 1. |
| `main/cam_plate_preprocess.c` | Stage 1 thuần C: Weber-contrast ROI detector + tách biển 2 dòng → dải `128×32×1`. |
| `main/cam_web.c` | HTTP port 80 (`/`, `/capture`, `/flash`, `/config`, `/health`, `/logs`, `/ocr`, `POST /ota`) + port 81 (`/stream`). |
| `main/app_cam.c` | Vòng lặp: `capture` → OCR 2-Pass → trả `ocr_result` / `ocr_error`. |
| `main/main.c` | Thứ tự khởi tạo bắt buộc: NVS → Arena → Wi-Fi → Camera → Link → Web. |

## Engine OCR — `SpotLPR-V3` INT8

Đã đo trên board thật (xem `edge_ai/cam_stream_ota`, `docs/edge-ai-ocr-SPEC.md`):

| Thông số | Giá trị |
| :--- | :--- |
| Model | `edge_ai/models/spotlpr_v3_clean_int8.tflite`, 497 KB, 4 op chuẩn |
| Tensor Arena | 108 KB `INTERNAL_DRAM`, fallback 256 KB PSRAM |
| Thời gian / pass | ~1.07 s trên Core 1 (240 MHz, `-O2`) |
| Độ chính xác đo được | `30M4253` 99.6%, `29A60225` 93.9% |
| Đầu vào | 1 kênh grayscale `128×32×1` (biển B&W in giấy A4) |

Pipeline 2 pass:

1. **Pass 1 (không flash)** — chụp → JPEG decode → Stage 1 Weber-contrast ROI →
   tách/gộp biển 2 dòng (`W/H < 2.0`) → dải 128×32 → `Invoke()` → Greedy CTC →
   hậu xử lý luật biển VN.
2. **Pass 2 (nếu `conf_1 < 0.75`)** — bật Flash GPIO4 → chờ 150 ms → bỏ 2 frame DMA
   cũ → chụp → **tắt ngay GPIO4 (< 400 ms chống brownout)** → chạy lại Stage 1 + 2.
3. Chọn kết quả có `confidence` **cao hơn** (không phải kết quả của pass sau —
   flash có thể làm cháy sáng và giảm conf).

## Build

```powershell
. .\tools\idf-env.ps1
python "$env:IDF_PATH\tools\idf.py" -C firmware/esp32-cam -B build build
```

Yêu cầu: `edge_ai/models/spotlpr_v3_clean_int8.tflite` phải tồn tại (file `.tflite`
không commit vào git — xem `.gitignore`). `CMakeLists.txt` báo `FATAL_ERROR` kèm
đường dẫn nếu thiếu.

Kết quả đo được (2026-12-14):

- `build/esp32-cam.bin` = **1,577,056 B (1.50 MB)**
- Partition `ota_0` / `ota_1` = 1.75 MB mỗi slot → **14% trống**
- Bootloader 0x6680 B, rollback bật (`CONFIG_BOOTLOADER_APP_ROLLBACK_ENABLE=y`)

## Nạp firmware — CHỈ QUA WI-FI OTA

> **Board này không hỗ trợ auto-flash qua USB.** Không chạy `idf.py flash` qua COM
> cho ESP32-CAM trong hệ thống này.

```powershell
# 1. Đọc IP từ log boot hoặc từ router (mặc định dự án: 192.168.1.9)
curl.exe http://192.168.1.9/health

# 2. Nạp .bin qua Wi-Fi
curl.exe -X POST --data-binary "@firmware/esp32-cam/build/esp32-cam.bin" `
    -H "Content-Type: application/octet-stream" http://192.168.1.9/ota
```

Hoặc mở `http://192.168.1.9/` trong trình duyệt → mục **Cập nhật firmware qua Wi-Fi**
→ chọn `.bin` → **Nạp firmware**.

Sau ~1 s board tự reboot vào slot mới. `esp_ota_mark_app_valid_cancel_rollback()`
ở đầu `app_main()` xác nhận bản mới hợp lệ; nếu board panic trước khi gọi được hàm
này, bootloader tự rollback về slot cũ.

Nếu STA không vào được AP, board phát SoftAP `ESP32-CAM-EDGE` (pass `spotcam123`):
OTA qua `http://192.168.4.1/ota`.

## Cấu hình

`idf.py menuconfig` → `Spot telemetry ESP32-CAM`:

| Option | Mặc định | Ý nghĩa |
| :--- | :--- | :--- |
| `CAM_WIFI_SSID` / `CAM_WIFI_PASS` | *(trống)* | STA — **phải cùng AP với ESP32-S3** để ESP-NOW cùng kênh và có IP cho OTA. **Không** điền giá trị thật vào Kconfig hay `sdkconfig.defaults` (cả hai đều được commit): đặt trong `.env` (`SPOT_WIFI_0_SSID` / `SPOT_WIFI_0_PASS`) rồi chạy `node tools/gen-firmware-secrets.mjs`, hoặc dùng `idf.py menuconfig` trên máy mình (`sdkconfig` bị `.gitignore` loại). Để trống → CAM bật SoftAP dự phòng. |
| `CAM_WIFI_TIMEOUT_S` | 12 | Chờ STA trước khi bật SoftAP dự phòng |
| `CAM_AP_SSID` / `CAM_AP_PASS` | `ESP32-CAM-EDGE` / *(đặt trong `.env`)* | SoftAP dự phòng (APSTA, vẫn giữ STA). Mật khẩu thật đi qua `SPOT_WIFI_AP_PASS` trong `.env`. |
| `CAM_ESPNOW_CHANNEL` | 1 | Chỉ dùng khi không đọc được kênh radio thật |
| `CAM_UART_FALLBACK` | y | Gửi/nhận thêm qua UART1 khi có dây |

## Endpoint

| Method | Path | Mô tả |
| :--- | :--- | :--- |
| GET | `/` | Trang HTML: stream, chụp mẫu, Test OCR, Flash, Debug, OTA |
| GET | `/health` | JSON: uptime, RSSI, heap, PSRAM, reset reason, verdict, kênh Wi-Fi |
| GET | `/logs` | Ring-buffer 8 KB log trong RAM (debug online, không cần UART) |
| GET | `/ocr` | Chạy 2-Pass OCR, trả `plate`, `confidence`, `flash_used`, `stage1_ms`, `stage2_ms`, `arena_used_bytes` |
| GET | `/capture` | Ảnh JPEG mẫu |
| GET | `/flash?on=0\|1` | Bật/tắt Flash LED GPIO4 thủ công |
| GET | `/config?size=qvga\|hvga\|vga&fps=N` | Đổi độ phân giải / FPS mục tiêu |
| POST | `/ota` | Nạp firmware `.bin` qua Wi-Fi |
| GET | `:81/stream` | MJPEG live stream |

## Test

```powershell
node tools/test-firmware.mjs
```

Phủ: `cam_evaluate`, `cam_build_*`, `cam_parse_capture` (`firmware/test/test_cam_p4.c`)
và `cam_health_*` (`firmware/esp32-cam/test/test_cam_health.c`).

## Chưa kiểm chứng trên phần cứng (cần xác nhận khi có board)

- Chất lượng ảnh QVGA ở khoảng cách ~45 cm với biển in A4.
- Brownout khi bật flash LED + Wi-Fi TX đồng thời (đã hạ TX xuống 13 dBm).
- Độ trễ OTA thực tế qua Wi-Fi phòng lab.
