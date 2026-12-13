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


---

## 4. Kiến trúc chốt (`SpotLPR-V3`) & Kết quả Benchmark INT8 (Bước 1 & 2)

### 4.1. Khảo sát dữ liệu & quy tắc Hold-out
- **Tập huấn luyện (`edge_ai/dataset_adapted/raw/wirqhuy-ocr/lp_ocr_dataset_vi`):**
  - `train.txt`: **5,314 ảnh** | `val.txt`: **1,329 ảnh** (75.2% là biển 2 dòng `W/H < 2.2`, 24.8% biển 1 dòng; độ dài `5..10` ký tự; bộ ký tự 37 chữ cái/số `0-9, A-Z, Đ` + 1 CTC blank = **38 lớp**).
  - Cải tiến `adapt_dataset.py`: tỷ lệ nén JPEG được chuẩn hóa theo kích thước ảnh gốc (ảnh nhỏ `< 65px` dùng `Q=68..85`, ảnh lớn `>= 120px` dùng `Q=24..45`) để kích thước khối 8×8 tương ứng vật lý với biển ~480px trên ESP32-CAM.
- **Tập Hold-out Test (`edge_ai/realcam picture/`):** Giữ nguyên toàn bộ **20 ảnh chụp thật `640×480`** (10 biển 1 dòng, 10 biển 2 dòng, gồm cả biển ngắn 6 ký tự nền tối chữ trắng `PC3268.jpg` và 4 ca tối/mờ) — **tuyệt đối không đưa vào train hay calibration**.
  - *Ghi chú nhãn thực tế:* Ảnh `29A2585.jpg` trên giấy in thực tế là **`29A / 258.85` (`29A25885`)** (tên file thiếu 1 số `8`).

### 4.2. Kiến trúc 2 giai đoạn cho `ESP32-D0WD-V3` (ESP-IDF v5.5.3 + TFLite Micro)
1. **Stage 1 — Định vị ROI & Chuẩn hóa 1 dòng/2 dòng (`edge_ai/scripts/plate_preprocess.py`, thuần C):**
   - Thu nhỏ khung `640×480` → `160×120` Grayscale (`19.2 KB`), khử bóng đổ ngang bằng nền theo cột + gradient tương phản Weber (`|dx| / col_bg`) + box-blur tách biến (`~5 ms`, `0 KB` model).
   - Tự phân loại biển 2 dòng (`W/H < 2.0`) và ghép ngang `[Dòng trên | Dòng dưới]` (chồng biên 6%) thành dải chuẩn **`128×32×1` Grayscale**, kéo tương phản `[p2, p98] → [0, 255]`. Đã xác minh cắt đúng **20/20** ảnh thật.
2. **Stage 2 — `SpotLPR-V3` (Pure Conv2D + MaxPool2D + Softmax CTC, `edge_ai/scripts/train_spotlpr.py`):**
   - **Đầu vào:** `(1, 32, 128, 1)` `INT8` (Grayscale 1 kênh).
   - **Backbone (8 lớp Conv2D + ReLU6 + 3 MaxPool2D):** `Stem 3×3 s=2 (24)` → `Conv 3×3 (48)` → `MaxPool(2,2)` → `2×Conv 3×3 (80)` → `MaxPool(2,1)` → `2×Conv 3×3 (112)` → `MaxPool(2,1)` → `Conv 2×3 valid-H (128)` → `Context Conv 1×5 (128)` → `Head 1×1 (38)` → `Softmax`.
   - **Đầu ra:** `(1, 32, 38)` `INT8` → Greedy CTC decode (tự xử lý biển 6–10 ký tự như `PC3268`, `30M4253`, `51A00530`), Confidence = trung bình nhân xác suất đỉnh các ký tự giải mã được.
   - **Tương thích ESP-IDF v5.5.3:** Chỉ dùng op chuẩn `TFLITE_BUILTINS_INT8` (`CONV_2D`, `MAX_POOL_2D`, `RESHAPE`, `SOFTMAX`), chạy trực tiếp trên `esp-tflite-micro` + `esp-nn`.

### 4.3. Tài nguyên & Độ chính xác tổng quan (`spotlpr_tiny_int8.tflite`)

| Hạng mục | Giá trị đo được | Ngưỡng yêu cầu |
|---|---|---|
| Kích thước model INT8 (`edge_ai/models/spotlpr_tiny_int8.tflite`) | **486.9 KB** (`498,560 bytes`, 470,542 params) | `< 500 KB` (Đạt) |
| Ước lượng Tensor Arena (`esp-tflite-micro`) | **~122.0 KB** (top-2 activation = `72.0 KB`) | `< 137 KB` DRAM nội (Đạt) |
| Khối lượng tính toán & thời gian suy luận ước lượng (`ESP32 240 MHz`) | **~64.7M MACs** → ước lượng **~2.5 – 5.0 s / biển** (`esp-nn` INT8) | Chấp nhận được tại cổng RFID |
| Sai số lượng tử hóa (`FP32` → `INT8`, calib 300 ảnh adapted) | Val Plate: `54.03% → 54.03%` (**0.00% drop**), Val Char: `81.59% → 81.57%` | Ổn định tuyệt đối |
| **Hold-out 20 ảnh thật ESP32-CAM (Exact Plate Accuracy)** | **10/20 (50.0%)** theo tên file (**11/20 = 55.0%** nếu tính `29A2585.jpg` in thật là `29A25885`) | — |
| **Hold-out 20 ảnh thật ESP32-CAM (Character Accuracy)** | **76.6%** (riêng 16 ảnh đủ sáng không cần flash đạt **11/16 = 68.8% exact**) | — |
| Kích hoạt **Flash-Retry (`conf < 0.75`)** | **4/20 ảnh** — khớp chính xác **4/4 ca tối/mờ** (`30E13028`, `30F70179`, `30G43755`, `30G58236`) | Không kích hoạt nhầm trên ảnh rõ |

### 4.4. Bảng chi tiết 20 ảnh Hold-out (`edge_ai/realcam picture/`)

| Tên file (Ground Truth) | Dự đoán INT8 | Confidence | Đúng/Sai | Kích hoạt Flash-Retry (`< 0.75`) | Ghi chú |
|---|---|:---:|:---:|:---:|---|
| `29A2585.jpg` | `29A25885` | `0.963` | Sai* | Không | *Ảnh in thật là `29A 258.85` (đọc đúng ảnh thật) |
| `29A60225.jpg` | `29A60225` | `0.993` | **Đúng** | Không | Biển 1 dòng |
| `29C66073.jpg` | `90607` | `0.958` | Sai | Không | Nghiêng góc mạnh |
| `30A32867.jpg` | `30N32867` | `0.939` | Sai | Không | Lệch 1 ký tự (`A`→`N`) |
| `30A62539.jpg` | `30A62539` | `0.996` | **Đúng** | Không | Biển 2 dòng |
| `30E13028.jpg` | `3802` | `0.203` | Sai | **Có (Bật Flash)** | Tối + mất nét mép trái |
| `30E39814.jpg` | `30E39814` | `0.996` | **Đúng** | Không | Biển 2 dòng |
| `30F46564.jpg` | `30F46564` | `0.996` | **Đúng** | Không | Biển 2 dòng |
| `30F70179.jpg` | `70704` | `0.515` | Sai | **Có (Bật Flash)** | Rất tối + lóa |
| `30F80651.jpg` | `0F80651` | `0.989` | Sai | Không | Mất số `3` sát mép trái |
| `30F83605.jpg` | `30F83605` | `0.952` | **Đúng** | Không | Biển 1 dòng |
| `30F99844.jpg` | `30F99844` | `0.996` | **Đúng** | Không | Biển 2 dòng |
| `30G43755.jpg` | `84` | `0.313` | Sai | **Có (Bật Flash)** | Quá tối không flash |
| `30G58236.jpg` | `63K81` | `0.584` | Sai | **Có (Bật Flash)** | Đen đặc không flash |
| `30M4253.jpg` | `30M4253` | `0.914` | **Đúng** | Không | Biển 7 ký tự |
| `30V7921.jpg` | `30V79214` | `0.905` | Sai | Không | Dư 1 ký tự mép phải (`4`) |
| `31F5724.jpg` | `31F5724` | `0.994` | **Đúng** | Không | Biển 7 ký tự |
| `51A00530.jpg` | `51A00530` | `0.996` | **Đúng** | Không | Biển 1 dòng |
| `89A21762.jpg` | `69A0276` | `0.921` | Sai | Không | Biển 2 dòng hơi nghiêng |
| `PC3268.jpg` | `PC3268` | `0.995` | **Đúng** | Không | Biển 6 ký tự, chữ trắng nền đen |
