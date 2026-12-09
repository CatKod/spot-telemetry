# Module: `firmware/esp32-p4-chatbot`

- **Phạm vi sở hữu (AI-4):** Trợ lý hỏi đáp offline cho bãi đỗ xe trên `ESP32-P4`.
- **Toolchain / Framework:** **ESP-IDF v5.5.3**, target `esp32p4`, **rev 1.0**.
- **Contract tham chiếu:** `../../contracts/uart-protocol/README.md` (mục `ESP32-S3 ↔ ESP32-P4`).

## Trạng thái hiện tại (2026-12-09 23:54)

Project có **hai giai đoạn** trong cùng ngày, cần phân biệt rõ:

**Giai đoạn 1 — dựng lại bản tham chiếu.** Chép nguyên `D:\Esp32_Project\mipi_dsi`
để tách "lỗi firmware" khỏi "lỗi phần cứng". Build ra
`build/esp32-p4-chatbot.bin` = **565 824 B**, khớp từng byte với
`D:\Esp32_Project\mipi_dsi\build\mipi_dsi_panel.bin` (565 824 B) — bản đã chạy
thật trên board. Bước này **đã đạt mục đích**: panel sáng, chứng minh phần cứng
và cấu hình DSI đúng.

**Giai đoạn 2 — thay demo bằng UI EEZ Studio.** `main/lvgl_demo_ui.c` (3 vòng
cung Revenue / Sales / Costs) đã bị **xoá**: nó không nằm trong
`main/CMakeLists.txt` và `example_lvgl_demo_ui()` không được gọi ở đâu, nên là
code chết. UI thật hiện tại do EEZ Studio sinh ra trong `ui/src/ui/` và được
`main/chatbot_ui.c` điều khiển.

Verify hiện tại (đo lại lúc 23:54):

| Lệnh | Kết quả |
| :--- | :--- |
| `python "$env:IDF_PATH\tools\idf.py" -C firmware/esp32-p4-chatbot build` | xanh, `esp32-p4-chatbot.bin` = **612 320 B** (0x957e0) |
| `node tools/test-firmware.mjs` | `esp32_p4_chat` 93 pass, 0 fail |

Bin **612 320 B không còn khớp** `mipi_dsi_panel.bin` 565 824 B — khác biệt là
UI EEZ + LVGL font/theme, không phải tầng hiển thị. Khẳng định "khớp từng byte"
chỉ đúng cho giai đoạn 1.

**Đã nạp lên board và màn hình hiển thị đúng.**

## Tấm nền: ST7701S 480×640, KHÔNG phải JD9365

Đây là điểm đã gây tranh cãi và cần chốt bằng bằng chứng, không bằng suy đoán.

| Bằng chứng | Nội dung |
| :--- | :--- |
| `D:\Esp32_Project\mipi_dsi\build\mipi_dsi_panel.bin` | Build lúc 20:53 cùng ngày, kích thước **565 824 B** |
| `.../build/config/sdkconfig.json` của bản đó | `EXAMPLE_LCD_USE_ST7701 = true`, `LV_COLOR_DEPTH = 24` |
| Suy ra nhánh code đã chạy | `OLIMEX_MIPI_LCD_VERSION = 2` → **ST7701S, 480×640, RGB888, 1 lane 500 Mbps, DPI 16 MHz, LDO3 @ 2500 mV** |

Kết luận: **panel là ST7701S 480×640 và nó SÁNG với đúng cấu hình trên.**

Kết luận cũ trong `docs/p4-screen-diagnosis-2026-12-09.md` ("JD9365 800×1280")
là **SAI**, và driver vendor `esp_lcd_jd9365_10_1` đã bị **xoá** khỏi project.

### Vì sao firmware cũ vẫn tối dù tham số giống bản chạy được

Tham số hiển thị của bản cũ (1 lane 500 Mbps, DPI 16 MHz, 480×640) vốn **đúng**.
Nó không sáng vì những khác biệt **ngoài** bảng tham số:

1. **Driver tự viết** (`port_display.c`) thay vì `espressif/esp_lcd_st7701`
   v1.1.5 với `init_cmds` của tấm nền — thiếu/khác bảng lệnh khởi tạo thì panel
   không ra hình bất kể timing đúng.
2. **Thiếu cặp `disp_sleep(false)` + `disp_on_off(true)`** mà bản tham chiếu gọi
   sau `esp_lcd_panel_init()`. Không gọi thì panel ở trạng thái sleep.
3. Bản cũ dựng UI của mình ngay thay vì chạy demo đã kiểm chứng, nên không có
   mốc so sánh "cùng phần cứng, cùng firmware".

Đây chính là lý do phải **dựng lại** theo bản chạy được thay vì tiếp tục sửa
driver tự viết.

## Cấu hình hiển thị (chép nguyên từ `mipi_dsi`, không sửa)

| Thông số | Giá trị | Nguồn |
| :--- | :--- | :--- |
| Panel | ST7701S | `main/mipi_dsi_lcd_example_main.c` nhánh `CONFIG_EXAMPLE_LCD_USE_ST7701` |
| Độ phân giải | 480 × 640 | cùng file |
| Định dạng màu | RGB888 (24 bit) | nhánh `OLIMEX_MIPI_LCD_VERSION == 2` |
| DSI lane | 1 data lane @ 500 Mbps | cùng file |
| DPI clock | 16 MHz | cùng file |
| Porch | HSYNC 4, HBP 20, HFP 10, VSYNC 4, VBP 14, VFP 8 | cùng file |
| Nguồn PHY | LDO channel 3 @ 2500 mV | `EXAMPLE_MIPI_DSI_PHY_PWR_LDO_CHAN` |
| LVGL | 9.2.2, `LV_COLOR_DEPTH = 24` | `sdkconfig.defaults` |
| Backlight | `GPIO_NUM_NC` (-1) | `EXAMPLE_PIN_NUM_BK_LIGHT` |
| Reset | `GPIO_NUM_NC` (-1), reset mềm | `EXAMPLE_PIN_NUM_LCD_RST` |

`CONFIG_EXAMPLE_USE_DMA2D_COPY_FRAME=y` (DMA2D chép draw buffer) và
`CONFIG_EXAMPLE_MONITOR_REFRESH_BY_GPIO=y` giữ như bản gốc.

## Cấu trúc

| File | Vai trò | Có trong build firmware |
| :--- | :--- | :--- |
| `main/mipi_dsi_lcd_example_main.c` | DSI bus + DBI/DPI + LVGL port + `app_main`. Gọi `chatbot_ui_init()` / `chatbot_ui_tick()` trong `lvgl_api_lock`. | ✅ |
| `main/chatbot_ui.c/h` | **Lớp glue duy nhất được sửa tay** trong phần UI: nối `objects.*` của EEZ với logic chatbot, vẽ bong bóng chat, bàn phím ảo LVGL. | ✅ |
| `main/Kconfig.projbuild` | Chọn panel (`EXAMPLE_LCD_USE_ST7701`), DMA2D, monitor refresh. Bản gốc. | ✅ |
| `main/idf_component.yml` | `lvgl/lvgl 9.2.2` + `esp_lcd_st7701` / `ek79007` / `ili9881c` + `esp_io_expander_pca9536` (local). | ✅ |
| `components/esp_io_expander_pca9536/` | Component local, chỉ dùng cho nhánh V1. Bản gốc. | ✅ |
| `ui/design.eez-project` | **Nguồn thiết kế** — mở lại được bằng EEZ Studio. 3 màn: Chat / Bãi đỗ / Cài đặt. | (nguồn) |
| `ui/src/ui/*` | **Code sinh bởi EEZ Studio** — `ui.c`, `screens.c`, `styles.c`, `images.c`, `screens.h`, … **KHÔNG sửa tay.** | ✅ |
| `main/chatbot_core.c/h` | Build prompt / parse `[CMD:...]` / `tool_req` + `tool_res`. | ✅ |
| `main/chatbot_intent.c/h` | Chuẩn hoá tiếng Việt, 10 ý định, trích biển số / mã thẻ. | ✅ |
| `main/chatbot_reply.c/h` | Câu trả lời tiếng Việt từ `p4_context_t` / `tool_res`. | ✅ |
| `main/chatbot_parse.c/h` | Parse `ctx` và `tool_res` (JSON lồng nhau). | ✅ |

Bốn cặp `chatbot_*` **đã được khai báo trong `main/CMakeLists.txt` và có trong
firmware**. Chúng chỉ phụ thuộc C chuẩn (không include header ESP-IDF) nên vẫn
biên dịch được trên host — đó là lý do **93 test host** phủ được chúng.

`main/lvgl_demo_ui.c` (demo 3 vòng cung) đã bị **xoá**: không có trong
`main/CMakeLists.txt` và `example_lvgl_demo_ui()` không được gọi ở đâu, tức code
chết. Bản build đang chạy `chatbot_ui_init()`.

### Sinh lại UI

```powershell
node tools/eez/gen-p4-chatbot-ui.js
"C:\Users\kimvi\AppData\Local\Programs\eezstudio\EEZ Studio.exe" --build-project firmware/esp32-p4-chatbot/ui/design.eez-project
```

`gen-p4-chatbot-ui.js` ghi `ui/design.eez-project` từ hằng số trong script (kích
thước 480×640, danh sách ô đỗ); `--build-project` của EEZ Studio mới sinh ra
`ui/src/ui/*`. Template `ui.c` lấy từ `tools/eez/build-templates.json` (đã vá để
`#include <string.h>` và `loadScreen(SCREEN_ID_CHAT)`).

**Chuỗi phải là ASCII không dấu**: font dùng là Montserrat built-in của LVGL,
không có glyph tiếng Việt có dấu — chữ có dấu sẽ thành ô vuông.


## Build

```powershell
. .\tools\idf-env.ps1
python "$env:IDF_PATH\tools\idf.py" -C firmware/esp32-p4-chatbot set-target esp32p4
python "$env:IDF_PATH\tools\idf.py" -C firmware/esp32-p4-chatbot build
```

**Dùng `python "$env:IDF_PATH\tools\idf.py"`, không dùng `idf.py` trần.** Wrapper
`idf.py.exe` nuốt stdout trong một số cấu hình PowerShell và không in lỗi build.

### Cạm bẫy môi trường: extension VS Code kéo sang IDF v6.2

Máy này có **ba** bản ESP-IDF:

| Đường dẫn | Phiên bản | Dùng được cho P4? |
| :--- | :--- | :--- |
| `D:\ProgramData\Espressif\frameworks\esp-idf-v5.5.3` | 5.5.3 | ✅ bản đúng |
| `D:\ProgramData\Espressif\v6.2-beta1\esp-idf` | 6.2-beta1 | ❌ không build được |
| `D:\ProgramData\Espressif\frameworks\esp-idf-v5.2` | 5.2 | ❌ quá cũ |

`C:\Espressif\tools\eim_idf.json` đang trỏ `idfSelectedId` sang **5.5.3**, nhưng
extension ESP-IDF tự ghi đè `firmware/esp32-p4-chatbot/.vscode/settings.json`
thành `idf.currentSetup = D:\ProgramData\Espressif\v6.2-beta1\esp-idf`, rồi
reconfigure build dir bằng 6.2. Triệu chứng nhận dạng:

```
cc1.exe: error: unknown cpu 'esp32p4' for '-mtune'
```

`-mtune=esp32p4` chỉ tồn tại trong `v6.2-beta1\esp-idf\components\soc\project_include.cmake`
— grep toàn cây IDF 5.5.3 ra **0 hit**. Cách xác nhận build dir đang bị nhiễm:

```powershell
Select-String -Path firmware\esp32-p4-chatbot\build\compile_commands.json -Pattern "v6\.2-beta1"
```

Có kết quả ⇒ xoá `build/` và build lại. `tools/idf-env.ps1` đã được sửa để
**không** gọi `export.ps1` (script đó dò nhầm `idf5.5_py3.15_env` không tồn tại),
và `.vscode/settings.json` của project đã trỏ đúng 5.5.3.

## Ràng buộc rev 1.0

ESP-IDF v5.5 **loại trừ lẫn nhau** giữa rev < 3.0 và rev ≥ 3.0
(`components/esp_hw_support/port/esp32p4/Kconfig.hw_support`). Phải bật:

```
CONFIG_ESP32P4_SELECTS_REV_LESS_V3=y
CONFIG_ESP32P4_REV_MIN_100=y
```

Không bật thì tuỳ chọn "Rev v1.0" không xuất hiện, build mặc định ra rev 3.1 —
binary **từ chối boot** trên board rev 1.0. Đã có trong `sdkconfig.defaults`.

## `sdkconfig.defaults` và các file phụ

ESP-IDF đọc `sdkconfig.defaults` và **tự động** nối thêm
`sdkconfig.defaults.<target>` nếu file đó tồn tại (xem
`tools/cmake/kconfig.cmake:175`). Project này có:

| File | Vai trò |
| :--- | :--- |
| `sdkconfig.defaults` | Cấu hình chính: `LV_COLOR_DEPTH_24`, font Montserrat, `LV_USE_SYSMON`/`PERF_MONITOR`, rev 1.0. |
| `sdkconfig.defaults.esp32p4` | `SPIRAM=y`, `SPIRAM_MODE_HEX`, `SPIRAM_SPEED_200M`. Tự động áp dụng cho target `esp32p4`. |
| `sdkconfig.defaults.v1` | Chỉ dùng cho nhánh panel V1 (`OLIMEX_MIPI_LCD_VERSION == 1`, RGB565). **Không** tự động áp dụng — chép nội dung vào `sdkconfig.defaults` nếu chạy panel đời đầu. |

Cả ba file đều chép nguyên từ `D:\Esp32_Project\mipi_dsi` và **khớp từng byte**
với bản gốc (đã so sánh).

## Chưa làm (giai đoạn 3 — phần chatbot)

- **Cảm ứng / nhập liệu: CHƯA CÓ.** Không có `lv_indev_create()` nào trong
  project (grep `lv_indev` → 0 hit). Vì vậy `on_input_focus` và `on_send` trong
  `chatbot_ui.c` **không thể chạy** trên board hiện tại — bàn phím ảo và nút Gui
  chưa nhận được chạm. Cần xác định IC cảm ứng và bản đồ chân I2C trước.
- **Đường UART S3:** `chatbot_ui_request_tool()` đang là stub — luôn trả lời
  "Chua ket noi S3". `p4_build_tool_req()` đã có và đã test, nhưng thiếu HAL
  UART2 (GPIO32 TX / GPIO33 RX theo `docs/pinout-diagram.md`) và task đọc frame.
- **Thẻ SD:** `set_sd` đang hiển thị `--`. `port_sd.c` đã bị xoá cùng lần dựng
  lại; chân đã xác minh (`D0..D3 = GPIO39..42`, `CMD=44`, `CLK=43`, LDO4, slot 0)
  nhưng chưa có driver trong project này.
- **Luồng hội thoại thật:** `chatbot_ui.c` gọi thẳng `chat_parse_query()` +
  `chat_build_reply()` với `s_ui.ctx` — hiện `ctx` luôn rỗng vì chưa có UART.

## Test host

```powershell
node tools/test-firmware.mjs
```

`esp32_p4_chat` (93 test) và `esp32_cam_p4` (47 test) phủ chuẩn hoá tiếng Việt,
10 ý định, nhánh trả lời có/không context, parse `ctx` / `tool_res`. Hai suite này
**không** cần board và **không** phụ thuộc tầng hiển thị.
