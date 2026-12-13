# SPEC: Edge AI OCR Biển Số Xe trên ESP32-CAM (Grayscale & Flash-Retry)

> **Trạng thái:** Draft SPEC (Giai đoạn Domain Adaptation & Chuẩn bị huấn luyện)  
> **Phạm vi:** Pipeline dữ liệu (`edge_ai/`) và firmware suy luận Edge OCR (`firmware/esp32-cam/`).

---

## 1. Ràng buộc môi trường Demo & Kiến trúc đầu vào (B&W / Grayscale)

- **Biển số thực tế khi demo:** Chỉ sử dụng bản in **đen trắng (B&W)** trên giấy A4 đặt trước camera `ESP32-CAM AI-Thinker (OV2640)`.
- **Định dạng đầu vào mô hình:** **1 kênh Grayscale (`L`, 8-bit)** thay vì RGB 3 kênh.
  - Giảm 3× dung lượng tensor đầu vào và RAM đỉnh khi chạy trên ESP32.
  - Triệt tiêu hoàn toàn sai lệch cân bằng trắng (AWB ám xanh/vàng) của cảm biến OV2640 dưới đèn phòng.
  - Phù hợp 100% với tập biển số in đen trắng (không phụ thuộc màu nền biển trắng/vàng/xanh/đỏ).
- **Khuyến nghị tiền xử lý trên MCU:** Chuẩn hoá tuyến tính theo percentile (hoặc min-max stretch có kẹp biên) trên vùng ROI biển số trước khi quantize đưa vào mô hình, giúp giảm chênh lệch sáng/tối giữa các góc chụp.

---

## 2. Hồ sơ quang học thực tế từ 20 ảnh ESP32-CAM

Đo trên 20 ảnh chụp thật (`640×480`, `JPEG quality=15`, không flash) trong `edge_ai/realcam picture/` (kết quả chi tiết lưu tại `edge_ai/real_cam_profile.json`):

| Chỉ số (vùng ROI biển số) | Ảnh thật ESP32-CAM (trung vị, IQR) | Tập gốc online `wirqhuy-ocr` (trung vị) | Nhận xét chênh lệch miền (Domain Gap) |
|---|---|---|---|
| Độ sáng trung bình (`mean`) | **56.5** (52.4 – 61.8) | **130.0** (101.3 – 155.8) | Ảnh camera thật tối hơn **2.3×** |
| Mức mực đen (`p5`) | **22.5** (19.8 – 27.5) | **27.0** (14.0 – 48.2) | Mực in đen nằm quanh mức ~20–30 |
| Mức nền giấy trắng (`p95`) | **96.0** (89.8 – 105.2) | **219.5** (190.3 – 239.0) | Vùng sáng bị nén mạnh (**2.3×**) |
| Dải tương phản (`p95 - p5`) | **71.0** (60.8 – 84.2) | **185.5** (147.8 – 209.0) | Tương phản thấp hơn **2.6×** |
| Độ lệch chuẩn (`std`) | **22.3** (18.9 – 26.7) | **60.2** (46.4 – 69.8) | Ảnh phẳng hơn nhiều so với dataset gốc |
| Độ nét (`lap_var`) | **7.94** (6.0 – 9.0) | **7,997.6** | Ống kính OV2640 lấy nét mềm + nén JPEG |
| Gradient sáng trái→phải (`lr_grad`) | **−26.0** (−27.1 đến −22.2) | **+3.2** | Đổ bóng / tối góc rõ rệt theo phương ngang |
| Ca khó nhất (`30G58236.jpg`) | `mean=37.2`, `lap_var=2.1` | — | Gần như đen đặc không flash → cần Flash-Retry |

### Chiến lược Domain Adaptation (`edge_ai/scripts/adapt_dataset.py`)
Biến đổi toàn bộ tập `edge_ai/dataset/raw/wirqhuy-ocr` sang `edge_ai/dataset_adapted/` (giữ nguyên cấu trúc split `train`/`val` và file nhãn, **không rò rỉ dữ liệu giữa các split**):
1. **Chuyển Grayscale (`L`)**: Đồng bộ hoàn toàn với môi trường in đen trắng.
2. **Ánh xạ dải sáng & tương phản theo hồ sơ OV2640**:
   - ~80% mẫu mô phỏng điều kiện **không flash** (phân bố bám sát 20 ảnh thật: `p5 ∈ [16, 34]`, `p95 ∈ [72, 118]`, gamma nhẹ `0.85–1.25`).
   - ~10% mẫu mô phỏng điều kiện **rất tối** (giống `30G58236.jpg` / `PC3268.jpg`: `p95 ∈ [52, 75]`) để model vẫn biết hạ confidence đúng lúc hoặc cố đọc biên.
   - ~10% mẫu mô phỏng điều kiện **có bật Flash LED `GPIO4`** (`p5 ∈ [20, 40]`, `p95 ∈ [135, 205]`, có vùng sáng nhẹ ở tâm do đèn flash) để model hoạt động tốt trên cả frame chụp lần 2 có flash.
3. **Gradient chiếu sáng định hướng (Shading / Vignetting)**: Thêm gradient tuyến tính trái-phải (`±12..±32` mức xám) và trên-dưới (`±5..±18` mức xám) + vignetting nhẹ.
4. **Hiệu ứng quang học OV2640 & giấy in**: Làm mờ Gaussian nhẹ (`radius 0.5–1.3 px`), nhiễu hạt nhẹ (`sigma 1.5–4.0`), và nén lại qua JPEG (`quality 18–45`, tương đương `esp_camera` quality `15–22`).

---

## 3. Cơ chế Flash-Retry Fallback khi Confidence thấp (Firmware ESP32-CAM)

> **Mục tiêu:** Giải quyết các biển số in đậm/tối hoặc thiếu sáng (như `30G58236.jpg`) mà không phải bật đèn flash chói mắt ở mọi lượt xe.

### 3.1. Luồng xử lý (2-Pass Adaptive Capture)

```text
[Trigger: RFID quẹt thẻ -> ESP32-S3 gửi yêu cầu đọc biển]
                         │
                         ▼
         Pass 1: Chụp KHÔNG Flash (GPIO4 = LOW)
                         │
                         ▼
             Chạy Edge OCR -> (plate_1, conf_1)
                         │
              conf_1 >= FLASH_RETRY_THRESHOLD ?
                ├── YES ──▶ Trả về (plate_1, conf_1, flash_used=false)
                └── NO  ──▶ Pass 2:
                              1. Bật Flash: gpio_set_level(GPIO4, 1)
                              2. Chờ 150 ms ổn định AEC/AGC + bỏ 2 frame DMA cũ
                              3. Chụp 1 frame mới
                              4. Tắt Flash NGAY: gpio_set_level(GPIO4, 0)
                              5. Chạy Edge OCR -> (plate_2, conf_2)
                              6. So sánh:
                                 if (conf_2 > conf_1)
                                     chọn (plate_2, conf_2, flash_used=true)
                                 else
                                     chọn (plate_1, conf_1, flash_used=false)
                         │
                         ▼
         Gửi kết quả tốt nhất về ESP32-S3 (UART NDJSON)
```

### 3.2. Tham số cấu hình đề xuất

| Tham số | Giá trị mặc định đề xuất | Ý nghĩa |
|---|---|---|
| `FLASH_RETRY_THRESHOLD` | `0.75` | Dưới ngưỡng này sẽ tự động kích hoạt Pass 2 bật Flash |
| `FLASH_WARMUP_MS` | `150 ms` | Thời gian chờ đèn LED sáng ổn định + OV2640 chỉnh phơi sáng |
| `FLASH_FLUSH_FRAMES` | `2` | Số frame cũ trong ring-buffer DMA cần `fb_get`/`fb_return` bỏ đi |
| `FLASH_MAX_ON_MS` | `400 ms` | Giới hạn cứng thời gian bật `GPIO4` để tránh nóng LED & sụt áp |
| `FLASH_COOLDOWN_MS` | `1500 ms` | Thời gian nghỉ tối thiểu giữa 2 lần nháy flash liên tiếp |

### 3.3. Yêu cầu an toàn phần cứng & giao thức
- **Chống sụt áp (Brownout):** LED Flash trên `GPIO4` tiêu thụ dòng lớn (~150–300 mA). Firmware **bắt buộc** tắt `GPIO4 = LOW` ngay sau khi `esp_camera_fb_get()` hoàn tất (trước khi chạy suy luận OCR và trong mọi nhánh `return`/lỗi).
- **Trường dữ liệu báo cáo thêm (tùy chọn tương thích ngược):** Khi gửi JSON kết quả về `ESP32-S3`, có thể bổ sung metadata `flash_used: bool`, `conf_no_flash: float`, `conf_flash: float` (hoặc log debug) để tiện đánh giá hiệu quả thực tế khi demo.
- **Fallback mức hệ thống:** Nếu kết quả tốt nhất sau cả 2 lần chụp vẫn có `confidence` thấp hơn ngưỡng mở cổng tự động, vẫn giữ nguyên luồng cảnh báo/duyệt tay trên Admin Dashboard.
