# Edge AI OCR — Dataset & ESP32-CAM Stream/OTA (`edge_ai`)

Thư mục này chuẩn bị dữ liệu và công cụ thu thập ảnh thực tế từ `ESP32-CAM` trước khi huấn luyện mô hình OCR biển số Việt Nam.

## 1. Cấu trúc thư mục

- `dataset/` — Tập dataset biển số xe Việt Nam tải từ `duynt0319/vietnamese-license-plate` (~7,482 file gồm `automatic/plates/train/*.png`, `ocr/`, `raw/`, kèm nhãn `glyph_train.json` / `audit.json`).
- `realcam picture/` — 20 ảnh chụp thật từ `ESP32-CAM` (in đen trắng trên giấy A4, đặt tên theo đúng biển số) dùng làm mẫu hiệu chuẩn miền quang học (domain calibration).
- `real_cam_profile.json` — Hồ sơ quang học đo từ 20 ảnh thật (`mean=56.5`, `p5=22.5`, `p95=96.0`, `dyn=71.0`, `lr_grad=-26.0`, `lap_var=7.94`).
- `dataset_adapted/` — Tập 6,643 ảnh đã biến đổi sang **Grayscale (B&W)** khớp đặc tính OV2640 (`normal_no_flash` 80%, `low_light` 10%, `flash_on` 10%), tái tạo tự động trong ~14 giây bằng `python edge_ai/scripts/adapt_dataset.py`.
- `scripts/` — Bộ script phân tích (`analyze_real_cam.py`) và chỉnh sửa hàng loạt (`adapt_dataset.py`).
- `docs/edge-ai-ocr-SPEC.md` — SPEC chi tiết về ràng buộc **in đen trắng (Grayscale-first)** và cơ chế **Flash-Retry Fallback** (bật LED `GPIO4` chụp lại khi confidence thấp rồi chọn bản có confidence cao hơn).
- `cam_stream_ota/` — Firmware **ESP-IDF (v5.5+)** chạy trên `ESP32-CAM AI-Thinker` gồm:
  - **Stream video MJPEG** trực tiếp lên web (`http://<ip>:81/stream`).
  - **Giao diện Web** tại `http://<ip>/`: xem video live, nút chụp & tải ảnh mẫu `.jpg` (`/capture`), bật/tắt đèn Flash `GPIO4` (`/flash`).
  - **Nạp firmware qua Wi-Fi (OTA)** tại `POST /ota`: chọn file `.bin` ngay trên trình duyệt để cập nhật firmware mới không cần rút `GPIO0` / cắm USB-TTL.

## 2. Build & nạp firmware (Ưu tiên OTA qua Wi-Fi)

> **Ghi chú phần cứng thực tế:** `ESP32-CAM` này **không thể nạp tự động** qua USB — nếu nạp dây phải ấn thủ công nút **`GPIO0`**, **`RST` trên đế nạp** và **`RST` trên chip** theo đúng quy tắc.
> Vì `ESP32-CAM` hiện đã được nạp sẵn firmware hỗ trợ **Wi-Fi OTA**, từ nay về sau chỉ cần **build ra `.bin` rồi nạp trực tiếp qua OTA** trên trình duyệt (`http://<ip>/`).

```powershell
. .\tools\idf-env.ps1
python "$env:IDF_PATH\tools\idf.py" -C edge_ai/cam_stream_ota set-target esp32
# (Tùy chọn) Nhập Wi-Fi router nhà bạn trong menuconfig -> Edge AI ESP32-CAM Stream & OTA
# Nếu để trống, CAM tự phát Wi-Fi SoftAP: ESP32-CAM-EDGE / 12345678 (IP 192.168.4.1)
python "$env:IDF_PATH\tools\idf.py" -C edge_ai/cam_stream_ota menuconfig
python "$env:IDF_PATH\tools\idf.py" -C edge_ai/cam_stream_ota build
python "$env:IDF_PATH\tools\idf.py" -C edge_ai/cam_stream_ota -p COM10 flash monitor
```

## 3. Quy trình thu thập 10 ảnh thật & nâng cấp OTA

1. Mở trình duyệt tới `http://<ip>/` (xem IP in ra trên `monitor`, hoặc `http://192.168.4.1/` nếu dùng SoftAP).
2. In một số biển số từ `dataset/automatic/plates/train/` (hoặc `dataset/raw/`), đặt trước `ESP32-CAM` ở đúng khoảng cách thực tế.
3. Bấm **Chụp & Tải Ảnh Mẫu (.jpg)** để lấy ~10 ảnh thật từ camera → dùng để căn chỉnh độ sáng/mờ/góc nghiêng hàng loạt lên tập `dataset/` trước khi train.
4. Các lần sửa code về sau chỉ cần build ra `edge_ai/cam_stream_ota/build/cam_stream_ota.bin`, mở `http://<ip>/` và upload trực tiếp qua khung **Cập nhật Firmware qua Wi-Fi (OTA)**.
