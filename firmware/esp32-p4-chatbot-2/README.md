# `esp32-p4-chatbot-2` — model needle2 chạy trên ESP32-P4, trả lời qua UART

Đây là project **chatbot tối giản**: nạp firmware, cắm USB, mở terminal 115200,
gõ câu hỏi. Không Wi-Fi, không HTTP, không màn hình — chỉ một đường I/O là **cổng
nạp code**.

Ba tài liệu, đọc theo thứ tự:

| File | Nội dung |
| :--- | :--- |
| `MODULE.md` | Project là gì, số đo thật, ràng buộc rev 1.0, bẫy PIE, cách build/flash/dùng |
| `TECHNICAL-DEBT.md` | Việc **cố ý chưa làm** (model tiếng Việt, nối UI LVGL, cửa sổ 256, cảm ứng, actuator) kèm điều kiện coi là xong |
| `NOTICE`, `LICENSE` | GPL-3.0, kèm attribution cho engine Apache-2.0 và định dạng `.cact` của Cactus |

## Chạy nhanh

```powershell
cd firmware/esp32-p4-chatbot-2
. .\tools\idf-env.ps1
python "$env:IDF_PATH\tools\idf.py" build
.\tools\flash.ps1
```

Rồi mở terminal nối tiếp ở **115200 8N1** trên cổng nạp (COM7 ở máy này), đợi
`EVT READY` (~30 s, vì board tự chạy benchmark + self-test), và gõ:

```
dim the bedroom lights to 55 percent
```

Không cần terminal? Dùng script có sẵn:

```powershell
python tools\capture.py 120                              # log boot
python tools\ask.py "dim the bedroom lights to 55 percent"  # một câu, in trả lời
```

## Trước khi flash lần đầu

`models/needle2.cact` (13.7 MB) **không nằm trong Git** (`*.cact` bị ignore).
Copy từ project tham chiếu:

```powershell
Copy-Item D:\GitHub\needle2-esp32-p4\models\needle2.cact .\models\
```

Model đi vào partition riêng ở `0x1A0000`, nên khi chỉ sửa code thì
`.\tools\flash.ps1 -App` là đủ (nhanh hơn nhiều so với nạp lại 13.7 MB).

## Con số trên board này

| Mục | Giá trị |
| :--- | :--- |
| Decode 2 core | **110 ms/token — 9.1 tok/s** |
| Decode 1 core | 143 ms/token — 6.97 tok/s |
| Cold start | 2.32 s |
| Prefix priming | 12.2 s (một lần, 105 token) |
| Binary | 498 512 B |

Board là **ESP32-P4 rev 1.0** ⇒ 360 MHz, PSRAM 200 MHz. Đó là lý do 110 ms thay vì
98 ms của project tham chiếu (rev 3.2, 400 MHz, PSRAM 250 MHz). Chi tiết và bằng
chứng: `MODULE.md`.

Board này là bản **32 MB PSRAM / 16 MB flash** (log: `Found 32MB PSRAM device`).
Sau khi nạp model 13.7 MB, còn **14.3 MB PSRAM** trống — đủ chỗ cho UI LVGL khi
tới lúc nối hai project.
