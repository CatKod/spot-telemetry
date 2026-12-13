# Nợ kỹ thuật — `firmware/esp32-p4-chatbot-2`

Ghi ngày 2026-12-10. Đây là những việc **cố ý chưa làm** trong phiên dựng project,
kèm điều kiện để coi là xong. Thứ tự trong mỗi mục là thứ tự nên làm.

Trạng thái nền: engine chạy đúng trên board (110 ms/token, 9.1 tok/s, 2.32 s cold
start, tool call đúng — xem `.work/STATE-esp32-p4-chatbot-2.md`). Mọi mục dưới đây
là **mở rộng**, không phải sửa lỗi.

---

## 1. Model chưa biết tiếng Việt và chưa biết thiết bị thật

> **Đã chốt hướng đổi schema (2026-12-12), đã thi hành xong (v4, 2026-12-13):**
> bản thi hành ở
> [`docs/p4-chatbot-schema-v3-SPEC.md`](../../docs/p4-chatbot-schema-v3-SPEC.md).
> `gate_barrier` và `slot_light` bị **bỏ** — cái đầu vì nó cho phép mở cổng mà
> không cần RFID + đối chiếu biển số, cái sau vì mạch không có phần cứng.
> Thay bằng `chat_reply(kind)` với enum đóng 5 giá trị, toàn bộ tiếng Anh.
> Schema còn 3 tool, prefix 171 → 95 token. Đo trên `gcp-runs/v4/parking.cact`:
> **266/338 = 78.7%**, `find_car` 100%, `count_free_slots` 100%.
>
> **Train từ nay chạy trên Google Cloud** (§11 của SPEC v2), không dùng WSL nữa.
> Xem mục 1b dưới đây.
>
> **Nợ còn lại của model — `refuse` chỉ 50.9% (56/110).** Đã đo xong và kết luận
> **không sửa được** bằng dữ liệu lẫn bằng bias decode: logit margin giữa `call`
> và `refuse` chồng lấn, đẩy ngưỡng τ cứu `refuse` thì mất 12.5 điểm
> `count_free_slots`. Chi tiết và bảng Pareto: §9 của SPEC v3. Đây là **trần của
> mô hình 45M**, không phải lỗi thi hành.

**Vấn đề.** `models/needle2.cact` là model của Cactus Compute, huấn luyện cho một
bộ tool giả định bằng tiếng Anh: `set_brightness(room, percent)` với 4 phòng
`kitchen / living_room / bedroom / bathroom`. Tokenizer là BPE 8192 token, không có
tiếng Việt có dấu. Đây là **xi măng của demo**, không dùng được cho sản phẩm.

**Việc phải làm.**
1. Chốt schema thiết bị thật của bãi đỗ xe (đèn, barrier, màn LED, loa…) — mỗi
   tool một entry grammar, giới hạn tham số bằng enum/range như `TOOLS_JSON` hiện tại.
2. Train tokenizer tiếng Việt 4–6K token trên corpus thật (hội thoại bãi đỗ +
   tên đường + biển số). Đây là bước quyết định chất lượng; model không tự "biết"
   tiếng Việt từ tokenizer tiếng Anh.
3. Train model 15–25M tham số (trần dense Q4 với 32 MB PSRAM là ~28–35M; điểm ngọt
   15–25M — xem `docs/p4-screen-diagnosis-2026-12-09.md` §6).
4. Export qua Cactus sang `.cact`, ghi đè `models/needle2.cact`, flash lại
   `0x1A0000`. **Không cần sửa code** nếu giữ nguyên hình học
   (27 layer / d_model 512 / 4 lane / vocab ≤ 8192); đổi vocab thì phải sửa
   `ND_VOCAB` trong engine.

**Xong khi:** hỏi 20 câu tiếng Việt tự nhiên, ≥18 câu ra đúng tool + đúng tham số,
và `tools/pc_check.py` (harness host) cho kết quả giống hệt board từng ký tự.

**Ước lượng:** ~3 tuần cho bản Hybrid (LLM → JSON intent → template), theo đúng
đánh giá đã ghi trong `docs/p4-screen-diagnosis-2026-12-09.md` §6.

---

## 1b. Vòng train đã chuyển lên Google Cloud (2026-12-12)

**Không còn là nợ — đã giải.** Trước đây train bằng `tools/train_wsl.sh` trên
RTX 3050 4 GB trong WSL, và 4 GB VRAM gây `CUDA_ERROR_OUT_OF_MEMORY` trong
reduction (phải siết `XLA_PYTHON_CLIENT_MEM_FRACTION=0.70` mới qua).

Từ 2026-12-12 vòng train chạy trên một L4 24 GB ở GCP, dùng xong là xoá:

```powershell
cd D:\GitHub\cactus\training\smart-parking
.\.venv\Scripts\python.exe tools\gcp_train.py --tag v1 --epochs 7
```

| Mục | Giá trị (đo 2026-12-12) |
| :--- | :--- |
| Project | `project-093e5405-4dae-491a-b2f`, billing đã bật |
| GPU quota | `NVIDIA_L4_GPUS = 1` (A100 = 0) ⇒ **một máy một lúc** |
| Máy | `g2-standard-4` + 1× L4 24 GB, SPOT, **`europe-west1-b`** |
| Artifact | 87.8 MB (nặng nhất `checkpoints/needle2.pkl` 86.2 MB) |
| Kết quả | `gcp-runs/<tag>/` — adapter + **`parking.cact`** build sẵn |
| Một vòng | **≈11 phút**; `val 0.0016`, `.cact` 13,737,807 B, tag `0x05E12A83` |

**Hai ràng buộc của môi trường, đều là org policy — không sửa được ở project:**

1. `constraints/compute.vmExternalIpAccess = DENY` toàn organization ⇒ **không
   VM nào được có external IP, kể cả IP tĩnh**. Vì vậy VM chạy `--no-address`;
   internet qua **Cloud NAT**, SSH qua **IAP tunnel** (`iap.googleapis.com` đã
   bật, `--tunnel-through-iap`).
2. **L4 spot chỉ còn ở `europe-west1-b`.** `us-central1-a/b/c`, `us-east1-b`,
   `us-west1-a` đều `stockout` khi đo.

**Ba lỗi đã gặp thật và đã sửa trong script** (ghi lại để không đoán lại lần
nữa):

| Triệu chứng | Nguyên nhân thật | Sửa |
| :--- | :--- | :--- |
| `CalledProcessError: exit status 1` ở `instances create` | Không phải `--accelerator` xung đột, cũng không phải hết quota: **org policy chặn external IP** | `--no-address` + NAT + IAP |
| `exit status 9` / "connection closed" giữa lúc cài driver | `apt-get install nvidia-driver-*` kết thúc bằng `systemctl restart systemd-logind`, giết session SSH đang chạy nó | cài bằng `nohup ... &` rồi poll `nvidia-smi` |
| `nvidia-smi: couldn't communicate with the NVIDIA driver` | driver có nhưng **module chưa nạp** | `sudo modprobe nvidia` |

Chi tiết đầy đủ, gồm bảng quota và lệnh tạo NAT: **§11 của
[`docs/p4-chatbot-schema-v2-SPEC.md`](../../docs/p4-chatbot-schema-v2-SPEC.md)**.

**Vẫn giữ `train_wsl.sh`** — đường dự phòng khi không có mạng hoặc không muốn
tốn tiền. Không xoá.

**Image: Ubuntu trần, tự cài driver.** `deeplearning-platform-release` không có
family CUDA nào với tên dễ đoán (đã thử 12 tên, tất cả not found) nên dùng
`ubuntu-os-cloud/ubuntu-2204-lts` và `train_gcp.sh` bước 0 cài
`nvidia-driver-580-server` (đo được: `NVIDIA L4, 23034 MiB, 580.196.07`).

**Đã chạy thật thành công 2026-12-12** (`--tag v1 --keep`): VM tạo qua org
policy, driver cài qua bẫy systemd-logind, train 6 epoch, build `.cact`
13.74 MB tag `0x05E12A83`. Kết quả ở `gcp-runs/v1/`.

---

## 2. Chưa nối vào UI LVGL (`firmware/esp32-p4-chatbot`)

**Vấn đề.** Hai project chạy song song và **không biết nhau**:
- `firmware/esp32-p4-chatbot` — UI EEZ Studio + LVGL 9.2.2 + panel ST7701S 480×640,
  nhưng phần "chatbot" là logic chuỗi viết tay (`chatbot_intent.c`), **không có LLM**;
  `chatbot_ui_request_tool()` vẫn là stub "Chua ket noi S3".
- `firmware/esp32-p4-chatbot-2` — có LLM thật, nhưng chỉ nói qua UART.

**Việc phải làm.**
1. Tách phần engine của chatbot-2 thành component dùng được
   (`components/needle` đã độc lập; chỉ cần bỏ `main.c` khỏi đường phụ thuộc UI).
2. Trong project UI, thay `chat_parse_query()` + `chat_build_reply()` bằng
   `engine_generate_turns()` + `dispatch_call()`. Cần một task riêng vì
   `engine_generate` chặn 6–13 s/request — **không được gọi trên task LVGL**.
3. Đấu dây callback: `engine_token_cb` → cập nhật bong bóng chat theo từng token
   (đã có sẵn `chatbot_ui.c` vẽ bong bóng).
4. Bố trí PSRAM: log boot cho `esp_psram: Found 32MB PSRAM device` — board là bản
   **32 MB PSRAM / 16 MB flash**. Sau khi model 13.7 MB + KV cache vào chỗ, còn
   **14.3 MB PSRAM trống** (`MEM now psram=14309928/14155776`) và **327 KB internal
   RAM** (`internal=327739/253952` — block lớn nhất chỉ 253 KB). UI LVGL (draw buffer
   + ảnh) phải nằm trong 14.3 MB đó. Đo lại trước khi cấp draw buffer lớn; nếu cần
   thêm thì bỏ ảnh/giảm refresh.

**Xong khi:** gõ câu trên màn hình, bong bóng chat hiện câu trả lời, `ACT` in ra
UART cùng lúc, không panic vì hết PSRAM, và UI không bị treo trong lúc model chạy.

**Chặn:** cảm ứng chưa có (`lv_indev` → 0 hit trong project UI). Không có cảm ứng
thì không nhập được câu hỏi trên panel — xem mục 5.

---

## 3. Cửa sổ ngữ cảnh 256 position

**Vấn đề.** `window=256` (log boot: `EVT ready ... window=256`), trong đó **105
position** đã bị prefix tool chiếm ⇒ một lượt chỉ còn ~151 position cho hội thoại.
Reference dùng "bounded KV window with pinned sinks" để cuộn: giữ các token sink ở
đầu, bỏ dần ở giữa. Với hội thoại dài, chất lượng sẽ giảm dần chứ không lỗi.

**Việc phải làm.**
1. Đo chất lượng khi vượt 256 position: chạy `!convcheck` với hội thoại dài, xem
   `matched=` và câu trả lời lệch từ đâu.
2. Nếu cần: tăng window (attention cost tăng tuyến tính; PSRAM cho KV cache phải
   tính lại), hoặc cải tiến sliding window.
3. Cân nhắc: prompt ngắn hoá — ví dụ chỉ nhét tool nào cần vào prefix thay vì cả
   `TOOLS_JSON`.

**Xong khi:** 10 lượt hỏi–đáp liên tiếp vẫn trả lời đúng ngữ cảnh, có số đo
`!convcheck` chứng minh.

---

## 4. Không có HTTP server (cố ý, nhưng có thể cần lại)

**Vấn đề.** Đã bỏ để giảm bề mặt. Hệ quả: **chỉ một client tại một thời điểm**, và
chỉ qua dây. Muốn test từ PC phải cắm USB.

**Việc phải làm nếu cần:** port lại `net_server.c` + `net_iface.h` từ
`D:\GitHub\needle2-esp32-p4` (chúng không phụ thuộc gì vào phần đã cắt). Nhưng trước
đó phải giải bài Wi-Fi: P4 **không có radio**, reference dùng ESP32-C6 qua ESP-Hosted
trên SDIO, mà SDIO/SDMMC lại chia chân với thẻ SD. Đây là quyết định phần cứng,
không phải phần mềm.

**Xong khi:** có lý do rõ ràng (demo từ xa? nhiều client?) và đã chọn được đường
mạng. Nếu chỉ để tiện debug thì **không nên** làm — UART đã đủ.

---

## 5. Cảm ứng cho panel (chặn mục 2)

**Vấn đề.** `firmware/esp32-p4-chatbot` không có `lv_indev_create()`. Panel sáng và
hiện UI nhưng **không nhận chạm**, nên bàn phím ảo và nút "Gửi" trong `chatbot_ui.c`
không thể chạy.

**Việc phải làm:** xác định IC cảm ứng (đọc BSP hãng / đo bus I2C), khai báo
`lv_indev` + đăng ký driver, map toạ độ theo panel 480×640.

**Xong khi:** chạm vào ô nhập, bàn phím ảo hiện, gõ được, và nút Gửi gọi
`on_send`.

---

## 6. Actuator thật

**Vấn đề.** `tool_set_brightness()` chỉ `printf("ACT ...")`. Không có PWM/relay/DSI
backlight nào được điều khiển. Đúng cho giai đoạn đo, sai cho sản phẩm.

**Việc phải làm:** mỗi tool trong `TOOL_TABLE` cần một hàm thật; giữ nguyên dòng
`ACT` để vẫn chấm được từ log.

**Xong khi:** đèn thật sáng/tắt theo lệnh, và log `ACT` vẫn khớp với trạng thái
phần cứng.

---

## 7. Việc nhỏ nhưng nên dọn

- `main.c` còn hai cảnh báo `-Wunused-function` (`split_report`, `split_tail_c`) —
  là probe đo của reference, không dùng ở đây. Xoá hoặc thêm `!micro` dùng chúng.
- `tools/capture.py` và `tools/ask.py` dùng `pyserial` của python env IDF — đã chạy
  được, nhưng nếu đổi máy phải cài lại (`python -m pip install pyserial`).
- `tools/flash.ps1` hard-code `COM7`; đã cho override qua `$env:PORT`.
- Chưa có `MODULE.md` và `README.md` cho project này (project UI có `MODULE.md` làm
  mẫu). Nên viết khi chốt xong hình dạng code.
