# ĐẶC TẢ CHỐT — P4 chatbot schema v2 (3 tool, tiếng Anh)

**Trạng thái: ĐÓNG BĂNG (FROZEN).** Mọi quyết định đã chốt ngày 2026-12-12.
Phiên sau chỉ việc thi hành, không cần quyết lại gì.
Tài liệu thăm dò trước đó (`p4-chatbot-schema-v2.md`) đã hết hiệu lực — giữ lại
chỉ để tra lý do.

**Train từ nay chạy trên Google Cloud**, không dùng WSL/RTX 3050 nữa. Xem **§11**
trước khi train: trạng thái GCP đã kiểm, cách chạy, và thứ tự kiểm tra sau khi có
kết quả.

---

## 1. Quyết định đã chốt

| # | Câu hỏi | Quyết định |
| :--- | :--- | :--- |
| 1 | `reply` là tool riêng hay gộp? | **Tool riêng** `reply(text)`. Tổng cộng **3 tool**. |
| 2 | 3 câu chit-chat trả lời tiếng Việt? | **Không.** Toàn bộ bằng **tiếng Anh**. Không đụng tokenizer. |
| 3 | Siết quyền `find_car`? | **Không.** Để tra tự do. |
| 4 | Giữ `gate_barrier`? | **Bỏ.** Cho phép mở cổng mà không cần RFID + biển số. |
| 5 | Giữ `slot_light`? | **Bỏ.** Mạch không có phần cứng. |

Vì sao bỏ `gate_barrier` (quan trọng, đừng đảo lại): nghiệp vụ bãi xe là mở cổng
**chỉ khi** RFID hợp lệ **và** biển số khớp session `ACTIVE` (`README.md` §6).
Giữ tool này trên P4 nghĩa là bất kỳ ai nói *"open the gate"* là cổng mở — leo
thang đặc quyền bằng ngôn ngữ tự nhiên. Model gọi **đúng** (5/5 câu); lỗi nằm ở
schema cho phép nó tồn tại. Việc mở cổng thuộc `stm32h7` + `esp32-s3-gateway`
(`gateway_core.c`).

Vì sao bỏ `slot_light`: `tool_slot_light` (`main.c:665`) chỉ `printf("ACT ...")`,
không điều khiển gì. Mạch không có LED/relay theo ô đỗ.

---

## 2. Schema cuối cùng — 3 tool

### JSON nguồn chân lý

Ghi vào `training/smart-parking/data/tools/parking_tools.json` (dạng pretty),
rồi firmware dùng dạng compact bên dưới.

```json
[
  {
    "name": "count_free_slots",
    "parameters": { "type": "object", "properties": {}, "required": [] }
  },
  {
    "name": "find_car",
    "parameters": {
      "type": "object",
      "properties": {
        "plate": { "type": "string" },
        "card": { "type": "integer", "minimum": 1000, "maximum": 9999 }
      },
      "required": []
    }
  },
  {
    "name": "reply",
    "parameters": {
      "type": "object",
      "properties": { "text": { "type": "string" } },
      "required": ["text"]
    }
  }
]
```

### Dạng compact cho `main/tools_schema.h`

Sinh bằng `json.dumps(sep=(",", ":"))`, **không xuống dòng, không khoảng trắng**:

```c
#define TOOLS_JSON \
"[{\"name\":\"count_free_slots\",\"parameters\":{\"type\":\"object\"," \
"\"properties\":{},\"required\":[]}}," \
"{\"name\":\"find_car\",\"parameters\":{\"type\":\"object\",\"properties\":{" \
"\"plate\":{\"type\":\"string\"}," \
"\"card\":{\"type\":\"integer\",\"minimum\":1000,\"maximum\":9999}}," \
"\"required\":[]}}," \
"{\"name\":\"reply\",\"parameters\":{\"type\":\"object\",\"properties\":{" \
"\"text\":{\"type\":\"string\"}},\"required\":[\"text\"]}}]"
```

**Đừng tự gõ tay.** Chạy `tools/check_schema_sync.py` — nó so byte-by-byte và
fail nếu lệch dù chỉ một dấu cách.

---

## 3. Ngân sách token — ĐÃ ĐO, không cần đo lại

Đo bằng tokenizer 8192 thật, với prefix `<|im_start|>user\n<tools>…</tools>`:

| Phương án | Prefix | Bytes |
| :--- | ---: | ---: |
| Cũ — 4 tool (có `gate_barrier`, `slot_light`) | **171** | 627 |
| Mới — 3 tool (có `reply`) | **95** | 362 |
| 2 tool, không `reply` (để so) | 69 | — |

**Tiết kiệm 76 token mỗi lượt.** Cửa sổ 256, prefix 95 ⇒ còn **161 token** cho
câu hỏi + câu trả lời (trước đây chỉ ~85).

Đây là lý do bỏ 2 tool có lợi kép: bỏ được quyền nguy hiểm **và** rộng cửa sổ ra
gấp đôi. `reply` tốn 26 token — đáng, và vẫn thừa chỗ.

Ngưỡng an toàn: prefix **không được vượt ~200**. Vượt là câu hỏi bị cắt giữa
token, triệu chứng đã gặp: `UnicodeDecodeError ... invalid continuation byte`
(`tools_schema.h` dòng 20-23).

---

## 4. Hành vi 3 câu chit-chat

Tất cả trả lời bằng **tiếng Anh**, qua tool `reply(text)`.

| Câu người dùng | `text` trả về (mẫu — train ≥8 biến thể/câu) |
| :--- | :--- |
| `hi` | `Hello. I am the parking lot assistant.` |
| `who are you` | `I am an offline assistant for this parking lot.` |
| `what can you do` | `I can count free slots and find a car by plate or card.` |

**Bắt buộc ≥8 biến thể mỗi câu.** Nếu chỉ một mẫu, model học thuộc lòng và lặp
lại đúng chuỗi đó cho mọi câu — kể cả khi người dùng hỏi khác đi.

Vì sao phải là tool mà không phải `answers: []`: định dạng train
(`needle/model/finetune.py:211`) luôn bọc câu trả lời trong `<tool_call>`.
`answers=[]` sinh `<tool_call>[]</tool_call>` ⇒ firmware không thấy `"name"` ⇒ in
`ACT none`. Người dùng gõ "hi" sẽ nhận đúng chữ `ACT none`. Không có lời chào.

Vì sao `reply` chạy được **không cần sửa engine**: grammar đã hỗ trợ chuỗi tự do
(`ND_T_STRING` không enum ⇒ `ND_G_VAL_STR` ở `nd_grammar.c`); `arg_str()`
(`main.c:550`) đọc được `text`. Không đụng `nd_grammar.*`, không đụng
`finetune.py`.

---

## 5. Việc phải sửa — firmware

| File | Thay đổi |
| :--- | :--- |
| `main/tools_schema.h` | `TOOLS_JSON` → schema 3 tool ở §2. `CONV_FOLLOWUP` **phải đổi** (đang là `"open the gate for 20 seconds"` — câu đó không còn tool). Đề xuất: `"find the car with plate 30H30347"`. `SELFTEST_QUERY` giữ nguyên (`count_free_slots`). Cập nhật khối comment đầu file: số token 172 → 95. |
| `main/main.c` | Xoá `tool_gate` (~606) và `tool_slot_light` (~665). Thêm `tool_reply` (`arg_str(args,"text",…)` → `printf("ACT reply text=%s\n", …)`). Sửa `TOOL_TABLE` (~688) còn 3 entry. |
| `tools/board_eval.py` | Xoá 5 case `gate_barrier` + 4 case `slot_light` khỏi `CASES`. Thêm 3 case `reply`. Xoá `LABELS = {"gate": ...}` (không còn dùng). |
| `tools/test_grammar.py` | Xoá case `gate_barrier`/`slot_light`. Thêm: `reply` hợp lệ → accept; `reply` thiếu `text` → reject. |

`tool_reply` giữ dòng `ACT` để vẫn chấm được từ log — đó là hợp đồng của bộ test.

## 6. Việc phải sửa — training

Thư mục: `D:\GitHub\cactus\training\smart-parking\`

| File | Thay đổi |
| :--- | :--- |
| `data/tools/parking_tools.json` | **Sửa TRƯỚC TIÊN** — đây là nguồn chân lý. Chép sang `tools_schema.h` sau. |
| `tools/gen_data.py` | Xoá `GATE_OPEN_PHRASES`, `GATE_CLOSE_PHRASES`, `HOLD_*`, `LIGHT_PHRASES`, `LIGHT_COLORS`, và các vòng lặp sinh chúng. Xoá `find_plate`/`find_card` **không** — vẫn giữ. Thêm `REPLY_BANK` cho 3 câu × ≥8 biến thể, sinh `Row(key, query, [{"name":"reply","arguments":{"text":…}}])`. |
| `OFF_TOPIC` | **Giữ nguyên.** Các câu đó vẫn phải trả `[]` — model phải phân biệt được "chào hỏi" (có `reply`) với "hỏi ngoài phạm vi" (không gì). |

## 7. Thứ tự thi hành

1. Sửa `data/tools/parking_tools.json`.
2. Sửa `tools/gen_data.py`, sinh lại `train/validation/test.jsonl`.
3. Train **một** lần — xem §11, chạy trên GCP bằng `tools/gcp_train.py`.
4. Build `.cact`: `train_gcp.sh` đã làm luôn bước này trên máy ảo. Nếu train
   cục bộ thì `needle.exe build checkpoints/needle2.pkl --lora checkpoints/parking_lora.pkl --out models/parking.cact`
5. **Đo desktop trước:** `path/to/tools/desktop_eval.py`. Không flash vội.
6. Chép `.cact` vào `firmware/esp32-p4-chatbot-2/models/`.
7. Sửa `tools_schema.h` + `main.c` (§5).
8. `check_schema_sync.py` → `test_grammar.py` → `idf.py build` → flash.
9. `board_eval.py -p COM14 --modes 0`, so với điểm desktop.

Bước 5 là chốt chặn: phiên trước board lệch desktop vì `think` bật/tắt, mất cả
một vòng đo mới phát hiện.

---

## 8. Tiêu chí nghiệm thu

- [ ] `check_schema_sync.py` → `byte-identical: yes`, 3 tool, mọi tên có trong `main.c`
- [ ] `test_grammar.py` → all pass; `reply` thiếu `text` bị **từ chối**
- [ ] Boot log: `EVT ready …`, prefix **~95 token**, self-test ra `ACT count_free_slots`
- [ ] `hi` → `ACT reply text=…` (có lời chào, **không** phải `ACT none`)
- [ ] `who are you` → `ACT reply text=…`
- [ ] `what can you do` → `ACT reply text=…`
- [ ] `open the gate` → **không** dispatch gì (tool đã bỏ). Kỳ vọng `ACT none` hoặc model gọi nhầm `find_car` — cả hai đều chấp nhận, miễn **cổng không mở**.
- [ ] `how many free slots are there` → `ACT count_free_slots`
- [ ] `find the car with plate 30H30347` → `ACT find_car plate=30H30347`
- [ ] Điểm `board_eval` ≥ điểm desktop trên cùng bộ câu

---

## 9. Bẫy đã gặp — đừng lặp lại

| Bẫy | Triệu chứng | Xử lý |
| :--- | :--- | :--- |
| Grammar chỉ nhận enum **chuỗi** | Boot: `ERR grammar non-string enum value`; board lên nhưng **0 tool** | Đã sửa 2026-12-10. Schema mới không có enum số nào, nên không chạm lại. |
| `<think>` bật làm model tự bác bỏ | `TOK <think>` → "no tool provides a count" → `[]` → `ACT none` | `s_show_think = 0` mặc định. Đo: 13/18 tắt, 9/18 bật. |
| Tên tool không mang nghĩa | `parking_status` chỉ 10.7% | Tên phải chứa từ người dùng hay nói. `count_free_slots` có cả "count" và "free slots". `reply` ngắn nhưng đúng việc. |
| Dataset tạo lại **sau** khi train | Adapter cũ hơn `data/*.jsonl` | So mtime `data/` với `checkpoints/parking_lora.pkl` trước khi build. |
| Bộ test quá nhỏ | 10 vòng train đều 13/18, không nhích | Sửa **dữ liệu**, không tinh chỉnh hyperparameter. `val loss` 0.0016 đã là sàn. |
| Flash nhầm model | `models/` có cả `needle2.cact` (model gốc Cactus) | Partition `model` ở `0x1A0000` phải chứa `parking.cact`. Kiểm `report_size.py` trước khi flash. |

---

## 10. Không nằm trong phạm vi lần này

- **Tiếng Việt.** Tokenizer BPE 8192 không có dấu. Sẽ là một dự án riêng (train
  lại tokenizer), không phải một lần đổi schema. Xem `TECHNICAL-DEBT.md` mục 1.
- **Nối UI LVGL.** `engine_generate` chặn 6–13 s/request, không được chạy trên
  task LVGL. `TECHNICAL-DEBT.md` mục 2.
- **Actuator thật.** `ACT` vẫn là `printf`. `TECHNICAL-DEBT.md` mục 6.
- **Mở cổng từ P4.** Cố ý loại bỏ, xem §1. Nếu sau này cần, đường đúng là P4
  phát `tool_req` qua UART cho S3, và S3 quyết định — không phải P4 tự mở.

---

## 11. Train trên Google Cloud (từ 2026-12-12)

Từ nay train bằng GCP, không dùng RTX 3050 4 GB trong WSL nữa. Lý do: 4 GB VRAM
gây `CUDA_ERROR_OUT_OF_MEMORY` trong reduction (xem `tools/train_wsl.sh` dòng
31-37), và mỗi lần train phải chờ máy laptop.

### 11.1 Trạng thái GCP — đo ngày 2026-12-12

Kiểm tra bằng `gcloud` thật, không suy đoán:

| Mục | Giá trị | Lệnh kiểm |
| :--- | :--- | :--- |
| CLI | Google Cloud SDK **594.0.1** | `gcloud version` |
| Tài khoản đang dùng | `catkingmv@gmail.com` (ACTIVE) | `gcloud auth list` |
| Project | `project-093e5405-4dae-491a-b2f` | `gcloud config list` |
| Billing | **đã bật** — `billingAccounts/01DF01-E3D4FB-ACBD3F` | `gcloud billing projects describe` |
| Máy ảo đang chạy | **không có** (đã dọn sau khi verify) | `gcloud compute instances list` |
| Bucket GCS | `gs://p4train-project-093e5405` (europe-west1, chưa dùng) | `gcloud storage buckets list` |
| Cloud NAT | `p4train-router` / `p4train-nat` ở `europe-west1` | `gcloud compute routers nats describe` |
| `iap.googleapis.com` | **đã bật** (cần cho SSH vào VM `--no-address`) | `gcloud services list --enabled` |

**Quota `us-central1` (đo được):**

| Quota | Giới hạn | Đang dùng |
| :--- | ---: | ---: |
| `NVIDIA_L4_GPUS` | **1** | 0 |
| `PREEMPTIBLE_NVIDIA_L4_GPUS` | 1 | 0 |
| `NVIDIA_T4_GPUS` | 1 | 0 |
| `NVIDIA_A100_GPUS` | **0** | 0 |
| `CPUS` | 200 | 0 |
| `SSD_TOTAL_GB` | 500 | 0 |

Quota `europe-west1` (nơi thực sự train) cũng y hệt: `NVIDIA_L4_GPUS = 1`.

Kết luận: **L4 là GPU duy nhất dùng được** (A100 = 0, T4 có 1 nhưng chậm hơn và
ít VRAM hơn cho cùng công việc). Vì `NVIDIA_L4_GPUS = 1`, chỉ chạy **một máy
một lúc** — script đã giả định vậy.

### 11.2 Vì sao `g2-standard-4` + L4, ở `europe-west1-b`

| Lựa chọn | Lý do |
| :--- | :--- |
| `g2-standard-4` | 4 vCPU / 16 GB RAM / **1× L4 24 GB**. Model 27 layer d_model 512 với batch 16 vừa thoải mái trong 24 GB — không cần siết `XLA_PYTHON_CLIENT_MEM_FRACTION` như trên 4 GB |
| `europe-west1-b` | **Zone DUY NHẤT còn L4 spot.** Đo bằng cách tạo thật ngày 2026-12-12: `us-central1-a/b/c`, `us-east1-b`, `us-west1-a` đều trả `stockout` (`ZONE_RESOURCE_POOL_EXHAUSTED_WITH_DETAILS`) |
| `--provisioning-model=SPOT` | Rẻ hơn ~60-70%; một vòng train ~11 phút nên mất máy giữa đường chỉ cần chạy lại |
| `--instance-termination-action=DELETE` | SPOT bị thu hồi thì xoá luôn, không để lại đĩa tính tiền |
| `--boot-disk-size=50GB` | Image 10 GB + driver + venv ≈ 15 GB. 100 GB không cần; `SSD_TOTAL_GB` = 500 nên không phải vấn đề quota, chỉ là trả tiền cho chỗ trống |
| Image `ubuntu-os-cloud/ubuntu-2204-lts` | **Đã kiểm:** `describe-from-family` → `ubuntu-2204-jammy-v20261210 READY` |

**2 ràng buộc của môi trường này, cả hai đều là org policy của Google, không
phải cấu hình của repo:**

1. **`constraints/compute.vmExternalIpAccess = DENY` ở mức organization**
   (`447651627157`). Project có `roles/owner` nhưng policy ở trên nên **không
   override được**. Hệ quả: mọi VM phải `--no-address`, **kể cả IP tĩnh cũng bị
   chặn** (đã thử: tạo được address, gắn vào VM thì `violated`).
   → Internet đi qua **Cloud NAT**, SSH đi qua **IAP tunnel**.
2. **L4 spot khan hiếm theo zone** — xem bảng trên.

**Cloud NAT + IAP đã tạo sẵn** (không phải script tự tạo — chạm vào mạng dùng
chung nên để ngoài):

```
gcloud compute routers create p4train-router --network=default --region=europe-west1
gcloud compute routers nats create p4train-nat --router=p4train-router \
    --region=europe-west1 --auto-allocate-nat-external-ips --nat-all-subnet-ip-ranges
gcloud services enable iap.googleapis.com
```

`default-allow-ssh` phủ `0.0.0.0/0` nên dải IAP `35.235.240.0/20` đã được phép.

**Driver: cài trong script, có hai bẫy đã gặp thật.**

Image `ubuntu-2204` **không** có driver, và `apt-get install nvidia-driver-580-server`
chạy được nhưng:

- Kết thúc bằng `systemctl restart systemd-logind`, thứ này **giết session SSH
  đang chạy lệnh cài**. Lần train đầu chết với `exit status 9` (connection
  closed) giữa lúc cài, trông y như lỗi mạng. Vì vậy `train_gcp.sh` chạy cài
  driver bằng `nohup ... &` rồi poll `nvidia-smi` tới khi lên.
- Module **không tự nạp** sau khi cài: `nvidia-smi` báo "couldn't communicate
  with the NVIDIA driver". Cần `sudo modprobe nvidia`.

Đo được trên VM thật: `NVIDIA L4, 23034 MiB, driver 580.196.07`, SecureBoot
disabled.

**Build `.cact` chạy luôn trên máy ảo** (thuần CPU), nên laptop chỉ tải về
`parking.cact` 13.74 MB thay vì vừa adapter vừa tự build.

### 11.3 Bộ artifact phải mang lên

`tools/gcp_payload.py` là danh sách **duy nhất**; nó in dung lượng thật:

```
data/train.jsonl              1,240,934   1.2 MB
data/validation.jsonl           190,470   186.0 KB
checkpoints/needle2.pkl      90,426,504   86.2 MB   <- nặng nhất
tools/gen_data.py                22,612   22.1 KB
tools/schema_budget.py            4,062   4.0 KB
tools/verify_toolchain.py         2,542   2.5 KB
tools/train_gcp.sh                4,994   4.9 KB
TOTAL required               92,085,093   87.8 MB
```

`.venv` và `.venv-cuda` **không** mang lên — chúng là đường dẫn Windows/WSL.
Máy ảo tự tạo venv Linux và cài `cactus-needle[train]==2.0.15`.

### 11.4 Chạy

```powershell
cd D:\GitHub\cactus\training\smart-parking

# 1. Xem trước, không tạo gì, không tốn tiền
.\.venv\Scripts\python.exe tools\gcp_train.py --tag v1 --dry-run

# 2. Chạy thật (~12-15 phút: 2 tạo máy + 8 cài + train + 2 kéo về)
.\.venv\Scripts\python.exe tools\gcp_train.py --tag v1 --epochs 7

# 3. Debug: giữ máy lại sau khi xong — ĐANG TÍNH TIỀN
.\.venv\Scripts\python.exe tools\gcp_train.py --tag v1 --keep
```

Script tự làm 6 bước: kiểm artifact → kiểm NAT → tạo VM → chờ SSH qua IAP →
copy lên → train → kéo kết quả về → **xoá VM trong `finally`**. Bước xoá nằm
trong `finally` vì lý do duy nhất khiến người ta mất tiền oan là script chết giữa
đường và để máy lại.

> **`--dry-run` không đụng vào GCP.** Đây là thứ đã phải sửa: bản đầu đặt
> `created = True` vô điều kiện, nên `--dry-run` vẫn gọi `gcloud compute
> instances delete` thật trong `finally`. Không tạo máy nào, nhưng một cái tên
> trùng instance đang có thì sẽ bị xoá. Giờ `created` chỉ True khi thật sự tạo.
> Đã kiểm: sau nhiều lần dry-run, `gcloud compute instances list` vẫn rỗng.

Kết quả về `gcp-runs/<tag>/`: `parking_lora.pkl`, **`parking.cact`** (build luôn
trên máy ảo), và `RESULT.txt`.

**Lần chạy thật đầu tiên — đo ngày 2026-12-12, `--tag v1 --keep`:**

```
=== 1/6 tạo VM ===        p4train-v1  RUNNING   (europe-west1-b, L4 spot)
=== 2/6 chờ SSH qua IAP ===  SSH sẵn sàng
=== 4/6 train ===         NVIDIA L4, 23034 MiB, 580.196.07
                          epoch 6/6  loss 0.0024  val 0.0016
=== build .cact ===       wrote parking.cact  13.74 MB  405 tensors
                          mixed[embedding=4,mhc=4,default=2]A8
```

Kiểm chứng kết quả: `parking.cact` = **13,737,807 bytes**, tag đầu file
`0x05E12A83` — đúng tag mà engine `components/needle` trên P4 đọc được (§ của
`TECHNICAL-DEBT`). Tổng thời gian một vòng ≈ **11 phút** (trong đó ~7 phút là
cài driver + venv).

### 11.5 Kiểm tra sau khi có kết quả

Đừng flash. Thứ tự:

```powershell
# 0. Tag .cact phải là 0x05E12A83, không phải 0x05E12A84 (engine P4 từ chối)
python -c "import struct;print(hex(struct.unpack('<I',open(r'D:\GitHub\cactus\training\smart-parking\gcp-runs\v1\parking.cact','rb').read(4))[0]))"

# a. So schema firmware với schema train - bắt lệch byte trước khi tốn 4 phút flash
cd D:\GitHub\spot-telemetry\firmware\esp32-p4-chatbot-2
python tools\check_schema_sync.py

# b. Đo trên desktop, dùng engine đầy đủ
python tools\desktop_eval.py

# c. Chỉ khi (a) và (b) đạt mới chép .cact vào models\ rồi flash
```

Lý do phải đo desktop trước: ở phiên trước board và desktop lệch nhau vì
`<think>` bật/tắt, và mất cả một vòng đo mới phát hiện (§9). Máy ảo không giúp
gì cho lỗi đó — nó chỉ làm vòng lặp nhanh hơn.

### 11.6 Chưa cần làm, nhưng nên biết

- **Bucket GCS.** Đã tạo `gs://p4train-project-093e5405` (europe-west1) trong
  lúc chẩn đoán, nhưng **script chưa dùng**. Hiện file đi thẳng qua
  `gcloud compute scp` (87.8 MB/lần). Nếu sau này chạy nhiều lần hoặc muốn giữ
  lịch sử adapter thì chuyển sang `gcloud storage cp` và thêm bước tải ở đầu
  `train_gcp.sh`.
- **API đã bật:** `compute`, `storage`, và `iap` (phải bật thì SSH mới vào được
  VM không external IP).
- **Không dùng service account riêng.** VM dùng default compute SA; mạng ra
  ngoài đi qua NAT và apt/pip qua internet thường, không cần quyền GCS.
- **Train lại không cần schema v2?** Script này độc lập với việc đổi schema ở
  §2. Nếu chỉ muốn train lại schema 4 tool hiện tại, chạy y hệt — không cần sửa
  gì trong §5/§6.
- **Nếu L4 hết ở `europe-west1-b`:** đổi `--zone`. Zone đã biết là stockout:
  `us-central1-a/b/c`, `us-east1-b`, `us-west1-a`. Kiểm nhanh bằng cách tạo thử
  một VM `--no-address` rồi xoá; đừng đoán.
