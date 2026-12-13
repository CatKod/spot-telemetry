# `esp32-p4-chatbot-2` — model needle2 chạy trên ESP32-P4, trả lời qua UART

Đây là project **chatbot tối giản**: nạp firmware, cắm USB, mở terminal 115200,
gõ câu hỏi. Không Wi-Fi, không HTTP, không màn hình — chỉ một đường I/O là **cổng
nạp code**.

Ba tài liệu, đọc theo thứ tự:

| File | Nội dung |
| :--- | :--- |
| `MODULE.md` | Project là gì, số đo thật, ràng buộc rev 1.0, bẫy PIE, cách build/flash/dùng |
| `TECHNICAL-DEBT.md` | Việc **cố ý chưa làm** (model tiếng Việt, nối UI LVGL, cửa sổ 256, cảm ứng, actuator) kèm điều kiện coi là xong |
| [`../../docs/p4-chatbot-schema-v3-SPEC.md`](../../docs/p4-chatbot-schema-v3-SPEC.md) | **BẢN CHỐT KỸ THUẬT — mốc v4.** Schema 3 tool (`find_car`, `count_free_slots`, `chat_reply`), tiếng Anh, prefix 95 token. Kết quả `gcp-runs/v4/parking.cact`: **266/338 = 78.7%** trên `.cact`, `find_car` 100%, `count_free_slots` 100%. §9 = chẩn đoán đóng v4 |
| [`../../docs/p4-chatbot-schema-v2-SPEC.md`](../../docs/p4-chatbot-schema-v2-SPEC.md) | Bản tiền nhiệm (2026-12-12). §11 = hạ tầng GCP, vẫn đọc được khi cần chi tiết quota/org policy |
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

## Huấn luyện lại model

Model domain (bãi đỗ xe) train trên **Google Cloud**, không phải máy local — mỗi
lần train dùng một VM L4 24 GB rồi xoá, không đụng tới laptop.

```powershell
cd D:\GitHub\cactus\training\smart-parking

# xem trước, không tạo gì, không tốn tiền
.\.venv\Scripts\python.exe tools\gcp_train.py --tag v1 --dry-run

# chạy thật (~12-15 phút), kết quả về gcp-runs\v1\
.\.venv\Scripts\python.exe tools\gcp_train.py --tag v1 --epochs 7
```

Điều kiện môi trường (đo 2026-12-12): `gcloud` SDK 594.0.1, project
`project-093e5405-4dae-491a-b2f`, billing đã bật, quota `NVIDIA_L4_GPUS = 1`
(A100 = 0) ⇒ **chỉ một VM một lúc**. VM ở `europe-west1-b` vì L4 spot ở
`us-central1` đã hết hàng.

**Hai ràng buộc org policy** (không sửa được ở project): không VM nào được có
external IP ⇒ VM chạy `--no-address`, internet qua Cloud NAT, SSH qua IAP
tunnel. Artifact phải mang lên: 87.8 MB.

Một vòng chạy thật: **≈11 phút**, `val 0.0016`, kết quả `parking.cact`
13,737,807 B, tag `0x05E12A83`.

**Đã chạy thật thành công** 2026-12-12 (`--tag v1`). Ba bẫy đã gặp và đã sửa
trong script — org policy chặn external IP, `apt` cài driver giết session SSH,
và module NVIDIA không tự nạp. Chi tiết ở `TECHNICAL-DEBT.md` mục 1b.

Sau khi train, **đừng flash vội** — thứ tự kiểm:

```powershell
# chung một cổng vào: gate v3 chạy mọi check nhẹ phải pass trước khi bật VM
python tools\gate_v3.py

# rồi mới chép gcp-runs\<tag>\parking.cact vào models\ và flash
Copy-Item D:\GitHub\cactus\training\smart-parking\gcp-runs\v4\parking.cact .\models\
.\tools\flash.ps1 -Model parking.cact
```

Toàn bộ quy trình, bảng quota, lý do chọn `g2-standard-4`, và các điểm **chưa
kiểm chứng**: **§11 của
[`docs/p4-chatbot-schema-v2-SPEC.md`](../../docs/p4-chatbot-schema-v2-SPEC.md)**.
Kết quả và chẩn đoán của mốc v4: **§9 của
[`docs/p4-chatbot-schema-v3-SPEC.md`](../../docs/p4-chatbot-schema-v3-SPEC.md)**.
