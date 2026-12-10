# Module: `firmware/esp32-p4-chatbot-2`

- **Phạm vi sở hữu:** chạy model needle2 trên ESP32-P4 và trả lời qua **UART0**.
- **Toolchain / Framework:** **ESP-IDF v5.5.3**, target `esp32p4`, **chip rev 1.0**.
- **Nguồn:** fork từ `D:\GitHub\needle2-esp32-p4` (GPL-3.0; engine Apache-2.0 —
  xem `NOTICE`). Giấy phép giữ nguyên.

## Vì sao tồn tại

`D:\GitHub\needle2-esp32-p4` là project **đo lường** của tác giả: nó phục vụ HTTP
trên Wi-Fi (ESP32-C6 qua ESP-Hosted trên SDIO) và có một trang test trên PC. Project
này giữ **engine** và **console**, bỏ **Wi-Fi + HTTP + thẻ SD**, để bàn giao một thứ
chỉ có một đường I/O: cổng nạp code. Cắm USB, mở terminal, gõ câu hỏi.

`firmware/esp32-p4-chatbot` (UI LVGL) là project **khác** và **không bị sửa**.
Việc nối hai project là nợ kỹ thuật — xem `TECHNICAL-DEBT.md` mục 2.

## Số đo trên board thật (2026-12-10, COM7)

| Mục | Giá trị |
| :--- | :--- |
| Binary | **498 512 B** (0x79b50), 68% app partition trống |
| PSRAM | **32 MB** (`Found 32MB PSRAM device`, 200 MHz) |
| Flash → PSRAM | 13 762 560 B trong **1.34 s = 10.27 MB/s**, crc32=0xad66e53d |
| Cold start | copy 1760 ms + open 151 ms + trim 414 ms = **2.32 s** |
| Decode, 2 core | **110 ms/token = 9.1 tok/s** |
| Decode, 1 core | 143 ms/token = 6.97 tok/s |
| Prefix priming (105 token) | **12.2 s** |
| Self-test | `set_brightness room=kitchen percent=30`, CONF 0.9995 |
| Hội thoại 2 call | `kitchen percent=80` + `bedroom percent=0`, CONF 0.9870 |
| Còn trống sau khi chạy | PSRAM 14.31 MB / 32 MB; internal 328 KB (block lớn nhất 254 KB) |

Reference đo 98 ms/token trên board **rev 3.2 @ 400 MHz / PSRAM 250 MHz**. Board này
là **rev 1.0 @ 360 MHz / PSRAM 200 MHz**, nên 110 ms là đúng tỉ lệ xung nhịp.

## Ràng buộc rev 1.0 — đọc trước khi sửa `sdkconfig`

`esptool flash_id` trên board này trả `Chip is ESP32-P4 (revision v1.0)`.
IDF 5.5 **loại trừ lẫn nhau** giữa rev < 3.0 và rev ≥ 3.0
(`components/esp_hw_support/port/esp32p4/Kconfig.hw_support`). Phải bật:

```
CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y
CONFIG_ESP32P4_REV_MIN_100=y
```

Hệ quả trực tiếp, **không thể vượt**:

| Giới hạn | Lý do |
| :--- | :--- |
| CPU tối đa **360 MHz** | 400 MHz cần rev ≥ 3.0 (`esp_system/port/soc/esp32p4/Kconfig.cpu:15`) |
| PSRAM tối đa **200 MHz** | 250 MHz cần rev ≥ 3.0 |

Bản reference dùng 400/250; copy `sdkconfig.defaults` của nó sang đây sẽ ra binary
**bị chip từ chối boot**.

## PIE: cái bẫy đã sửa, đừng sửa lại

Với rev < 3.0, IDF 5.5.3 áp **toàn cục** `-march=rv32imafc_zicsr_zifencei_xesppie`
(`components/esp_hw_support/CMakeLists.txt:204`) — tên cũ của tập PIE. Chip rev ≥ 3.0
mới dùng `..._xesploop_xespv`. Hai tên cho **cùng tập lệnh**, nhưng chỉ tên mới define
`__riscv_xespv`.

Đo bằng `gcc -E -dM`:

| `-march` | macro |
| :--- | :--- |
| `..._xesppie` | `__riscv_xesppie` |
| `..._xesploop_xespv` | `__riscv_xesploop`, `__riscv_xespv` |

Nếu cổng chỉ kiểm `__riscv_xespv` thì trên board này **mọi kernel PIE bị tắt** và
decode rơi về C vô hướng: **1664 ms/token (0.6 tok/s)**, `proj2bit` chiếm 90.5%.
Đã sửa ở một dòng duy nhất, `components/needle/include/nd_quant.h`:

```c
#if defined(__riscv_xespv) || defined(__riscv_xesppie)
#define ND_HAVE_PIE 1
```

Cả 4 file assembly (`pie_dot.S`, `pie_gemv.S`, `pie_attn.S`, `pie_fwht.S`) đã được
assemble thử bằng `_xesppie` — tất cả OK, nên đây là sửa đúng, không phải hack.
**Đây là thay đổi duy nhất trong `components/needle/`** so với reference.

## Đã bỏ gì so với reference

| Bỏ | Vì |
| :--- | :--- |
| `net_server.c`, `net_iface.h`, `main/web/` | Không HTTP |
| `net_network_start`, `net_server_start`, `net_lane_open/close`, `!net`, `!wifi` | Không Wi-Fi |
| `esp_hosted` dependency | P4 không có radio, ta không dùng |
| Toàn bộ nhánh SD (`sd_fat_open`, `cmd_sd_*`, `!sd *`, `!model card\|flash`, `model_swap`) | Không cần |
| `creds_from_hex()` | Chỉ phục vụ SSID |

`main/engine_iface.h` là `net_iface.h` **bỏ nửa mạng** — vẫn giữ `nd_turn`,
`engine_reply`, `engine_token_cb` và mọi prototype `engine_*`.

## Đã sửa so với reference

- `dispatch_call()`: model trả **một** `<tool_call>` chứa **mảng JSON nhiều object**
  (`[{"name":...},{...}]`). Bản reference tìm `"name"` đầu tiên rồi `return` ⇒ call
  thứ hai mất im lặng. Bản này duyệt từng object trong block (và từng block nếu
  có), in `EVT tool_calls=N`.
- `dma_install()`: `#if SOC_HAS(AHB_GDMA)` là cú pháp IDF 6.x; 5.5.3 chỉ có
  `SOC_<NAME>_SUPPORTED`, nên đổi sang `#ifdef`.

## Cấu trúc

| File | Vai trò |
| :--- | :--- |
| `main/main.c` | Toàn bộ: engine wiring, session pool, prefix priming, self-test, console REPL, probe đo. Fork của reference, đã cắt phần mạng/SD. |
| `main/engine_iface.h` | Kiểu `nd_turn`/`engine_reply` + prototype `engine_*`. |
| `main/tools_schema.h` | `TOOLS_JSON` (một tool `set_brightness`), `SELFTEST_QUERY`. |
| `components/needle/` | Engine + kernel PIE. Copy nguyên từ reference, chỉ sửa dòng `ND_HAVE_PIE` ở trên. |
| `models/needle2.cact` | 13 737 807 B, nạp vào partition `model` ở `0x1A0000`. |
| `partitions.csv` | nvs 0x9000 / phy 0x19000 / factory 0x20000 (0x180000) / model 0x1A0000 (0xD20000) |
| `sdkconfig.defaults` | rev 1.0, 360 MHz, PSRAM HEX 200M, 16 MB QIO 80M, console UART0 |
| `TECHNICAL-DEBT.md` | Việc cố ý chưa làm + điều kiện xong |
| `tools/idf-env.ps1` | Set env trỏ IDF 5.5.3 (chép từ `../../tools/idf-env.ps1`) |
| `tools/flash.ps1` | Nạp toàn bộ map hoặc chỉ app (`-App`) |
| `tools/capture.py` | Reset board, in UART ra stdout |
| `tools/ask.py` | Gửi một dòng, in những gì board trả lời |

## Build và nạp

```powershell
cd firmware/esp32-p4-chatbot-2
. .\tools\idf-env.ps1
python "$env:IDF_PATH\tools\idf.py" build
.\tools\flash.ps1          # app + bootloader + partition + model
.\tools\flash.ps1 -App     # chỉ app khi model đã nằm sẵn
```

**Dùng `python "$env:IDF_PATH\tools\idf.py"`**, không dùng `idf.py` trần: wrapper
`idf.py.exe` nuốt stdout trong một số cấu hình PowerShell.

### Cạm bẫy esptool của môi trường này

esptool 4.12.dev1 ở đây dùng **gạch dưới** cho cả subcommand và giá trị:
`write_flash`, `default_reset`, `hard_reset`, `--flash_mode`. Bản reference viết
bằng gạch ngang (`write-flash`, `default-reset`) và **sẽ fail** ở đây:

```
esptool: error: argument operation: invalid choice: 'write-flash'
```

### Cạm bẫy VS Code: extension kéo sang IDF v6.2

Máy có ba IDF: 5.2, **5.5.3**, 6.2-beta1. Extension ESP-IDF tự ghi
`.vscode/settings.json` trỏ `idf.currentSetup` sang 6.2 rồi reconfigure, gây:

```
cc1.exe: error: unknown cpu 'esp32p4' for '-mtune'
```

Xác nhận build dir bị nhiễm:

```powershell
Select-String -Path build\compile_commands.json -Pattern "v6\.2-beta1"
```

Có kết quả ⇒ xoá `build\` và build lại. Không dùng
`C:\Espressif\tools\Microsoft.v6.2-beta1.PowerShell_profile.ps1`.

## Dùng qua UART

Mở terminal 115200 8N1 trên cổng nạp (COM7 ở máy này). Gõ một dòng, Enter.
Mọi dòng không bắt đầu bằng `!` là một request gửi model.

```
turn off the bathroom lights and set the living room to 45 percent
```

```
CONF 0.9520
EVT done session=0 tokens=82 ms=13204 tps=6.21
ACT set_brightness room=bathroom percent=0
ACT set_brightness room=living_room percent=45
EVT tool_calls=2
```

Lệnh `!` (xem `!help`): `!bench [n]`, `!two [n]`, `!sessions 1|2`, `!convcheck`,
`!cores 1|2`, `!sink [n]`, `!free`, `!think 0|1`, `!cq ...`, `!micro`, `!fwht`,
`!quant`, `!log`, `!arith`, `!stages`, `!libm`, `!dma`.

`!think 0` bỏ hẳn khối `<think>` (ép `<think><\/think>\n<tool_call>`), nên model
chỉ còn chỗ cho một call — đó là hành vi của model, không phải lỗi dispatch.

Khi khởi động, board tự chạy: benchmark 8 token trên 2 core rồi 1 core, prime
prefix 105 token, và self-test hai lần. Tổng ~30 s trước khi `EVT READY`.
