# Module: `firmware/esp32-p4-chatbot`

- **Phạm vi sở hữu (AI-4):** Trợ lý hỏi đáp offline cho bãi đỗ xe, chạy trên `ESP32-P4` + màn hình 2.8" MIPI.
- **Toolchain / Framework:** **ESP-IDF v5.5.3**, target `esp32p4`, **rev 1.0**.
- **Contract tham chiếu:** `../../contracts/uart-protocol/README.md` (mục `ESP32-S3 ↔ ESP32-P4`).
- **Nhiệm vụ chính:**
  1. Nhận frame `ctx` từ `ESP32-S3` (số ô trống, ô có xe, trạng thái cổng) và trả lời người dùng.
  2. Gửi `tool_req` khi cần dữ liệu động (`GET_SLOTS`, `CHECK_CARD`, `GET_SESSION`), nhận `tool_res`.
  3. Hiển thị hội thoại lên màn 2.8" MIPI-DSI.

## Quyết định kiến trúc: KHÔNG dùng LLM

`MODULE.md` cũ ghi repo tham khảo `D:\GitHub\cactus`. Đã kiểm chứng và **loại bỏ**:

- `cactus` phát hành engine cho 17 platform (`macos-arm64`, `linux-x86_64`,
  `linux-riscv64`, `android-*`, `ios-*`, `wasm`, `wasm-component`...) —
  **không có target ESP32 / Xtensa / riscv32 MCU / FreeRTOS**. Kiểm chứng trực
  tiếp tại `D:\GitHub\cactus\cactus\agent\fetch.py` (`PLATFORMS`).
- Repo `cactus` không chứa mã nguồn C/C++ của engine (chỉ tải binary dựng sẵn).
- Không runtime LLM chuẩn nào (`llama.cpp`, `esp-dl`, `TFLite Micro`, `microTVM`)
  chạy được LLM tiếng Việt trên P4 rev 1.0 trong 32 MB PSRAM.
- **Đo thực nghiệm 2026-12-09:** chạy `cactus-compute 4.3.1` + `needle3.cact`
  trên PC với đúng 5 tool của dự án, 16 câu tiếng Anh → chọn đúng tool 7/12,
  từ chối đúng 1/4, **3 câu nguy hiểm** (gọi tool khi phải refuse), và
  `needle3.cact` 20 layer = **33.7 MB — lớn hơn toàn bộ 16 MB flash của P4**.
  Chi tiết: `.work/research-p4-runtime.md` mục Q1.5; harness chạy lại được:
  `tools/bench-needle-p4.py`.

> Lưu ý về một kết luận trước đây: "cactus không hỗ trợ ESP32" là **quá mạnh**.
> Chính xác hơn: không có *binary phát hành* cho ESP32, nhưng có *đường port*
> được tài liệu hoá (blog "Porting Needle 3": 581 tensor, prompt wire format,
> ladder rule, acceptance test cosine > 0.999). Port là khả thi về kỹ thuật;
> nó chỉ không đáng cho bài toán này — xem số đo ở trên.

Chi tiết đầy đủ + nguồn: `.work/research-p4-runtime.md`.

**Thay vào đó: chatbot dựa trên luật** — chuẩn hoá tiếng Việt (bỏ dấu, viết
thường, bỏ dấu câu), khớp từ khoá theo thứ tự ưu tiên, trích xuất biển số / mã
thẻ, trả lời bằng template từ dữ liệu thật. Không hallucination, độ trễ < 5 ms,
< 50 KB flash.

## Cấu trúc

| File | Vai trò |
| :--- | :--- |
| `main/chatbot_core.c` | Build prompt / parse tag `[CMD:...]` / build `tool_req` + `tool_res`. **Test host.** |
| `main/chatbot_intent.c` | Chuẩn hoá tiếng Việt (UTF-8 → ASCII), nhận diện 10 ý định, trích biển số + mã thẻ. **Test host.** |
| `main/chatbot_reply.c` | Sinh câu trả lời tiếng Việt từ `p4_context_t` hoặc `tool_res`. **Test host.** |
| `main/chatbot_parse.c` | Parse `ctx` và `tool_res` (kể cả JSON lồng nhau). **Test host.** |
| `main/chatbot_link.c` | UART2 (GPIO32 TX / GPIO33 RX) tới ESP32-S3 @115200. |
| `main/chatbot_console.c` | Nhập câu hỏi qua USB-Serial-JTAG (thay cho bàn phím cảm ứng khi UI chưa xong). |
| `main/app_p4.c` | Vòng lặp: câu hỏi → ý định → tool (nếu cần) → trả lời + vẽ lên màn hình. |
| `main/port_display.c` | **MIPI-DSI + LVGL 9.2.2**: LDO 3 @2500 mV, 1 lane 500 Mbps, DPI 16 MHz, 480x640 RGB888, DMA2D. |
| `main/ui_p4.c` | Bảng 10 ô đỗ (cập nhật từ `ctx`) + khung chat cuộn được. |

## Ý định hỗ trợ

| Ý định | Ví dụ | Nguồn dữ liệu |
| :--- | :--- | :--- |
| `FREE_SLOTS` | "còn mấy chỗ trống" | `ctx.free` |
| `SLOT_MAP` | "ô nào đang trống" | `ctx.occupied[]` |
| `FIND_CAR` | "xe của tôi 51A12345 ở đâu" | `tool_req GET_SESSION` → S3 |
| `CHECK_CARD` | "thẻ 1234 còn hạn không" | `tool_req CHECK_CARD` → S3 |
| `GATE_STATUS` | "cổng đang mở không" | `ctx.gate` |
| `FEE` | "phí gửi xe bao nhiêu" | chưa có bảng giá → nói thật là chưa có |
| `OPEN_GATE` | "mở cổng giúp tôi" | **luôn từ chối** — chatbot không điều khiển cổng |
| `GREETING` / `HELP` / `GOODBYE` | "chào", "làm được gì", "tạm biệt" | tĩnh |

## Build

```powershell
. .\tools\idf-env.ps1
idf -C firmware/esp32-p4-chatbot set-target esp32p4
idf -C firmware/esp32-p4-chatbot build
```

Kết quả: `build/esp32-p4-chatbot.bin` 543 792 B (0x84c30), 93% partition trống — đã gồm LVGL + driver ST7701S.

## Ràng buộc rev 1.0 (quan trọng)

ESP-IDF v5.5 **loại trừ lẫn nhau** giữa rev < 3.0 và rev ≥ 3.0
(`components/esp_hw_support/port/esp32p4/Kconfig.hw_support`). Phải bật:

```
CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y
CONFIG_ESP32P4_REV_MIN_100=y
```

Không bật thì tuỳ chọn "Rev v1.0" **không xuất hiện**, build mặc định ra rev 3.1 —
binary sẽ **từ chối boot** trên board rev 1.0. Đã có sẵn trong `sdkconfig.defaults`.

## Chưa làm

- ~~**Màn hình MIPI-DSI**~~ — **đã xong** `port_display.c`: dùng
  `espressif/esp_lcd_st7701` v1.1.5 với cấu hình tự viết (`num_data_lanes = 1`,
  480×640 RGB888, DPI 16 MHz, `init_cmds` của tấm nền). Thông số chép từ project
  đã chạy thật `D:\Esp32_Project\mipi_dsi` trên cùng board. **Chưa nhìn thấy hình
  thật** — mới chỉ build + link.
- **Cảm ứng CST826:** chưa có component chính thức trong `esp-bsp`; cần thử
  `esp_lcd_touch_cst816s` hoặc driver riêng. Hiện UI chưa nhận chạm.
- **Nhập liệu:** vẫn qua USB-Serial-JTAG (`chat_console_poll()`), không phải bàn
  phím cảm ứng. Khi có touch, thay bằng callback UI — phần còn lại không đổi.
- **Chưa nạp lên board nào.** Toàn bộ kiểm chứng là build + test host.

## Test

```powershell
node tools/test-firmware.mjs
```

`firmware/test/test_p4_chat.c` phủ chuẩn hoá tiếng Việt, 10 ý định, nhánh
trả lời có/không context, sinh câu trả lời từ `tool_res`, và parse `ctx` /
`tool_res` (JSON lồng nhau, ngoặc trong chuỗi, dữ liệu rác).
