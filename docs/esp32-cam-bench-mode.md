# ESP32-CAM — chạy một mình, không cần ESP32-S3

Bình thường node này chỉ chờ frame `capture` từ ESP32-S3 qua ESP-NOW hoặc
UART1. **Chưa có S3 thì nạp firmware xong board sẽ im lặng hoàn toàn**: không
xem được ảnh, không biết ảnh có đọc được biển số hay không, không biết board
có brownout hay không.

Chế độ bench (`CONFIG_CAM_BENCH_MODE`, **bật mặc định**) phát một Wi-Fi AP
riêng và một HTTP server nhỏ để kiểm tra board bằng điện thoại.

## Nạp và mở

```powershell
# 1. Nạp (đã build sẵn)
. .\tools\idf-env.ps1
idf -C firmware/esp32-cam -p COM5 flash monitor
```

Lấy số COM thật: `Get-CimInstance Win32_SerialPort | Select DeviceID, Name`
(hoặc xem Device Manager). Trên board có base nạp ESP32-CAM-MB, cắm thẳng USB
vào base.

```powershell
# 2. Nối Wi-Fi vào board
#    SSID:     spot-cam
#    Mật khẩu: spotcam123
```

```powershell
# 3. Mở
#    http://192.168.4.1/
```

Ba nút: chụp không flash, chụp có flash, đọc sức khoẻ. Bấm **"Sức khoẻ"**
trước khi chụp — nếu heap quá thấp thì chụp sẽ hỏng và không biết vì sao.

## Ba câu hỏi mà bench trả lời

### 1. Board có PSRAM không?

Xem `psram` trong `/health`:

| Giá trị | Nghĩa |
| :--- | :--- |
| `"present"` | Có PSRAM. Chụp được VGA, đổi `FRAMESIZE_QVGA` → `FRAMESIZE_VGA` nếu biển số chưa đọc rõ. |
| `"absent"` | Đã kiểm tra, board không có PSRAM. Giữ QVGA. |
| `"unknown_disabled"` | **Build này chưa bật `CONFIG_SPIRAM`**, nên chưa thể biết. Bật rồi build lại để có câu trả lời thật. |

Giá trị thứ ba quan trọng: nếu chỉ có `true`/`false` thì board có PSRAM mà
build chưa bật sẽ báo "không có" — đúng câu hỏi bench sinh ra để trả lời lại
bị trả lời sai.

Bật PSRAM:

```powershell
idf -C firmware/esp32-cam menuconfig
#  Component config → ESP PSRAM → Support for external, SPI-connected RAM
```

Hoặc thêm vào `sdkconfig.defaults`:

```
CONFIG_SPIRAM=y
CONFIG_SPIRAM_MODE_QUAD=y
CONFIG_SPIRAM_SPEED_40M=y
```

### 2. Flash LED có gây brownout không?

Board AI-Thinker cấp 5V qua USB, và TX Wi-Fi đỉnh + flash LED + camera DMA
cùng lúc là tổ hợp hay làm sụt áp. So sánh:

```powershell
# Lặp 20 lần mỗi loại rồi đọc lại sức khoẻ
1..20 | ForEach-Object { curl.exe -s -o NUL "http://192.168.4.1/capture?flash=0" }
1..20 | ForEach-Object { curl.exe -s -o NUL "http://192.168.4.1/capture?flash=1" }
curl.exe -s "http://192.168.4.1/health"
```

`reset` = `brownout` hoặc `brownout_count` > 0 nghĩa là có sụt áp. Cách chữa
theo thứ tự rẻ nhất:

1. Dùng nguồn 5V riêng (không lấy từ USB hub), hoặc tụ 470 µF gần chân 5V.
2. Giảm `CONFIG_ESP_PHY_MAX_WIFI_TX_POWER` (đang là 13 dBm).
3. Dùng flash ngoài thay vì LED onboard.

### 3. Ảnh ở 45 cm có đọc được biển số không?

Đây là câu hỏi **không thể trả lời bằng tài liệu**. Chụp thật ở đúng khoảng
cách ~45 cm (khoảng cách đặt biển số trước camera khi quẹt thẻ), rồi xem ảnh có phân biệt được
ký tự không.

Nếu không đọc được, thứ tự thử:

1. `jpeg_quality` 12 → 8 (file to hơn, nét hơn).
2. Đổi `FRAMESIZE_QVGA` → `FRAMESIZE_VGA` — chỉ khi `psram` = `present`.
3. Giảm khoảng cách, hoặc gắn thêm đèn hồng ngoại.

Kết quả đo được ghi vào `docs/hardware-bringup-checklist.md`.

## Endpoint

| Đường | Trả về |
| :--- | :--- |
| `GET /` | Trang HTML có nút |
| `GET /health` | JSON sức khoẻ (một dòng) |
| `GET /capture?flash=0\|1` | `image/jpeg` thật, hoặc `503` khi chụp hỏng |

`/health` trả `503`? Không — nó luôn trả `200` trừ khi JSON tràn buffer. Chụp
hỏng trả `503` để trang bench phân biệt được "không chụp được" với "chụp được
nhưng ảnh đen".

## Trả về chế độ bình thường

Bench và ESP-NOW dùng chung một radio, nên khi bench bật thì ESP-NOW **không**
được khởi tạo (xem `choose_radio()` trong `main.c`). Khi đã có S3:

```powershell
idf -C firmware/esp32-cam menuconfig
#  Spot telemetry ESP32-CAM → Bench mode  →  tắt
```

Nhớ đặt `CONFIG_CAM_ESPNOW_CHANNEL` trùng kênh Wi-Fi của S3.

## Giới hạn đã biết

- **Chưa có engine OCR.** `cam_port_ocr_read()` luôn trả `false`, nên mọi
  `capture` từ S3 vẫn trả `ocr_error` và rơi về fallback RFID. Bench cho xem
  ảnh thật, không nhận diện biển số.
- **Chưa chạy trên board thật.** Toàn bộ số liệu ở đây là từ build + unit
  test host, chưa phải từ silicon. Mục đích của chế độ này chính là để lấy
  số liệu đó.
- `frames_captured` / `frames_failed` trong `/health` **luôn là 0** ở chế độ
  bench: bộ đếm nằm trong `app_cam`, mà bench chụp trực tiếp qua adapter.
  Không sửa vì một bộ đếm sai còn tệ hơn không có — nhưng đừng tin số đó.
- Nhiệt độ chip luôn `null`: ESP32 classic không có cảm biến nhiệt.
