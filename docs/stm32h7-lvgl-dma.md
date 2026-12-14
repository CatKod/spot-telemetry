# LVGL + DMA trên STM32H723ZGT6 — ghi chú kỹ thuật

Ghi lại những gì đã **đo được** khi tích hợp LVGL 9.2.2 + EEZ Studio UI lên màn
3.5" ST7796U (SPI2). Mỗi mục dưới đây là một lỗi đã thực sự xảy ra trên board,
không phải suy đoán.

---

## 1. Kiến trúc

```
EEZ Studio (design.eez-project)
   └─> ui/src/ui/{screens,styles,images,ui}.c     <- code sinh tự động
         └─> app.c: cập nhật widget khi dữ liệu đổi
               └─> LVGL 9.2.2 (third_party/lvgl)  <- partial refresh
                     └─> lv_port_disp.c: flush_cb
                           └─> SPI2 + DMA1_Stream0 -> ST7796U
```

Sinh lại UI:

```powershell
node tools/eez/gen-h7-tft-ui.js
"C:\Users\kimvi\AppData\Local\Programs\eezstudio\EEZ Studio.exe" `
    --build-project firmware/stm32h7/ui/design.eez-project
```

## 2. Kết quả đo được (board thật, firmware Debug)

Đọc qua SWD, không dùng debugger:

```
arm-none-eabi-nm build/Debug/stm32h7.elf | grep g_disp_
STM32_Programmer_CLI -c port=SWD mode=hotplug -r32 0x20001618 20
```

| Bộ đếm | Giá trị đo | Ý nghĩa |
|---|---|---|
| `g_disp_flush_count` | 56 | số lần DMA đã chạy |
| `g_disp_flush_bytes_total` | 720 624 B | tổng byte gửi panel |
| `g_disp_flush_bytes_max` | **15 360 B** | lần lớn nhất = 320×24×2 |
| `g_disp_fallback_count` | **0** | không lần nào phải polling |
| `g_disp_dma_error_count` | **0** | DMA không lỗi |

**15 360 B << 153 600 B** (full screen 320×480×2) — đây là bằng chứng định lượng
rằng chỉ vùng thay đổi được gửi. Trung bình 12 868 B/lần.

Buffer DMA ở đúng vùng:

```
arm-none-eabi-nm -S build/Debug/stm32h7.elf | grep s_draw_buf
24000000 00003c00 B s_draw_buf_1     <- RAM_D1, 15 360 B
24003c00 00003c00 B s_draw_buf_2     <- RAM_D1, 15 360 B
```

## 3. Bốn cái bẫy đã thực sự gặp — và cách nhận ra

### 3.1 `LV_CONF_PATH` với dấu ngoặc kép → GCC báo `Invalid argument`

```
fatal error: \"D:/.../lv_conf.h\": Invalid argument
```

CMake biến `LV_CONF_PATH="${...}"` thành chuỗi có `\"` literal, GCC đọc thành tên
file chứa dấu ngoặc kép. **Chỉ dùng `LV_CONF_INCLUDE_SIMPLE`** và thêm thư mục
chứa `lv_conf.h` vào `-I`. Không đặt `LV_CONF_PATH`.

### 3.2 Tắt widget trong `lv_conf.h` làm build fail

`font/lv_font_fmt_txt.h` include `widgets/animimage/lv_animimage.h` và
`widgets/calendar/lv_calendar_header_dropdown.h`; hai header này có `#error` nếu
`LV_USE_IMAGE` / `LV_USE_DROPDOWN` = 0. LVGL **không cho** tắt widget qua macro
để tiết kiệm flash — phải dựa vào `--gc-sections` (đã bật sẵn).

Đừng tắt widget. Thay vào đó loại file ở mức CMake (`LVGL_EXCLUDED_DIRS`). Nhưng
chú ý: **không loại cả `/libs/`** — `libs/bin_decoder/` là decoder ảnh lõi và
`lv_init()` gọi `lv_bin_decoder_init()`; loại nó thì link báo:

```
undefined reference to `lv_bin_decoder_init'
```

### 3.3 Heap LVGL 24 KB không đủ → `MemManage_Handler`

Triệu chứng: màn hình trắng, `g_disp_flush_count = 0`, PC dừng ở
`MemManage_Handler`. Đọc `CFSR = 0x82` (bit1 `DACCVIOL`, bit7 `MMARVALID`) và
`MMFAR = 0x929204B5` — địa chỉ rác trông giống **giá trị pixel RGB565 bị hiểu
nhầm thành con trỏ**. Stacked PC trỏ về `lv_obj_get_local_style_prop()` ←
`lv_obj_set_x()`.

Nguyên nhân: `get_local_style()` gọi `lv_realloc(obj->styles, ...)`; khi hết heap
`lv_realloc` trả NULL và LVGL ghi tiếp vào `obj->styles == NULL`. 41 widget
top-level + 10 ô đổ không vừa 24 KB.

**Sửa: `LV_MEM_SIZE` = 64 KB.** Heap là biến `static` nên nằm DTCMRAM — chỉ CPU
đọc/ghi, không ảnh hưởng DMA. DTCMRAM sau khi sửa: 73 904 / 131 072 B (56%).

### 3.4 Thiếu `SPI2_IRQHandler` → LVGL treo ở `wait_for_flushing()`

Đây là bẫy khó nhất, vì **không có hard fault** và DMA có vẻ đã chạy.

`SPI_DMATransmitCplt()` trong `stm32h7xx_hal_spi.c` (dòng ~3380) ở chế độ
`DMA_NORMAL` **không** gọi `HAL_SPI_TxCpltCallback()`. Nó chỉ:

```c
__HAL_SPI_ENABLE_IT(hspi, SPI_IT_EOT);   /* bat ngat End-Of-Transfer */
```

rồi `SPI_IRQHandler()` mới là nơi gọi callback sau khi đợi TXP/TXC.

Trạng thái đo được lúc treo:

- `DMA1->LISR = 0x00000001` → `TCIF0 = 1`, DMA **đã xong**
- `DMA1_Stream0->NDTR = 0` → không còn byte
- `NVIC->ISER0 = 0x800` → DMA1_Stream0 bật, nhưng **SPI2 (IRQ 36) chưa bật**
- `PC = wait_for_flushing` (`lv_refr.c:1231`) → `while (disp->flushing);`

**Sửa: thêm `void SPI2_IRQHandler(void) { HAL_SPI_IRQHandler(&hspi2); }` và
`HAL_NVIC_EnableIRQ(SPI2_IRQn)` trong `SPI2_MspInit()`.**

Trước khi sửa: `flush_count = 0`. Sau khi sửa: `flush_count = 56`.

## 4. Ràng buộc phần cứng: DMA không thấy DTCMRAM

DMA1/DMA2 của H7 **không truy cập được** DTCMRAM (`0x20000000`) và ITCMRAM
(`0x00000000`). Linker script đặt `.data`/`.bss`/stack vào DTCMRAM, nên:

```c
uint8_t buf[1024];               /* SAI — DMA ghi 0 hoặc bỏ qua */
static uint8_t buf[1024];        /* SAI — cũng ở .bss = DTCMRAM */
DMA_BUFFER(uint8_t, buf, 1024);  /* ĐÚNG — section .dma_buffer = RAM_D1 */
```

`DMA_BUFFER` (xem `Core/Inc/dma_buffer.h`) + section `.dma_buffer` trong
`STM32H723xG_flash.ld` trỏ về `RAM_D1` (`0x24000000`).

Triệu chứng nếu đặt sai: màn hình nhiễu hạt / chỉ vẽ được một phần, **không hard
fault**. Kiểm tra bằng `arm-none-eabi-nm`: byte cao của địa chỉ phải là `0x24`,
không phải `0x20`.

## 5. Cách bật log LVGL ra UART

`lv_conf.h`: `LV_USE_LOG 1`, `LV_LOG_LEVEL LV_LOG_LEVEL_WARN`, `LV_LOG_PRINTF 1`.
`lv_port_disp.c` đăng ký `lv_log_register_print_cb()` in qua `stdout` (đã
retarget). Nhớ **tắt lại** khi release — mỗi dòng log tốn vài ms.

## 6. Lỗi byte order RGB565 — nguyên nhân "sai màu" và trông như "vỡ hình"

Đây là lỗi đã xảy ra thật trên board, chẩn đoán bằng cách so màu thiết kế với
màu hiện trên ảnh chụp màn hình.

**Triệu chứng:** ô "Có xe" màu đỏ `#ef4444` hiện thành **xanh navy**; viền ô
trống xanh lá `#10b981` hiện **hồng cánh sen**; nền ô trống `#ecfdf5` hiện
**vàng kem**. Toàn màn hình trông như bị nhiễu hoặc vỡ.

**Nguyên nhân:** LVGL lưu RGB565 little-endian (`{lo, hi}`), ST7796 ở
`COLMOD=0x55` nhận **byte cao trước**. Mỗi pixel bị đảo kênh.

Bảng tính tay đã dùng để xác nhận (ba màu khớp tuyệt đối với ảnh thật):

| Thiết kế | RGB565 | Nếu swap | Hiện ra |
|---|---|---|---|
| `#ef4444` đỏ "Có xe" | `0xEA28` | `0x28EA` | `rgb(40,28,80)` xanh navy |
| `#10b981` viền xanh lá | `0x15D0` | `0xD015` | `rgb(208,0,168)` hồng |
| `#ecfdf5` nền ô trống | `0xEFFE` | `0xFEAF` | `rgb(248,220,120)` kem |

**Chẩn đoán phân biệt:** swap *đồng đều toàn màn* nghĩa là mọi byte đến đủ,
chỉ sai thứ tự → timing SPI tốt, không mất byte, không phải lỗi DMA. Nếu mất
byte thì màu sẽ *không đoán trước được*, không khớp bảng trên.

**Sửa:** `swap_rgb565_bytes()` trong `lv_port_disp.c`, gọi **trước cả hai
đường gửi** (DMA và fallback polling). Đặt trước nhánh fallback là cố ý — đặt
sau thì đường dự phòng vẫn sai màu.

LVGL 9.2.2 **không có** `LV_COLOR_FORMAT_RGB565_SWAPPED` (chỉ có `RGB565 =
0x12` trong `lv_color.h`), nên không thể khai báo qua API; phải swap tay.

## 7. Font tiếng Việt có dấu

Font Montserrat built-in của LVGL được compile với `-r 0x20-0x7F` (**ASCII
only**) nên không có `ổ`, `Đ`, `ệ` — hiện ô vuông. File TTF gốc thì **có đủ**
(kiểm tra bằng đọc bảng `cmap` format 4: `U+1ED5`, `U+1EB5`, `U+1EC7`,
`U+0110` đều có), chỉ là range lúc compile thiếu.

**Cách làm:** sinh lại 3 font bằng `lv_font_conv`, **giữ nguyên tên symbol**
`lv_font_montserrat_14/16/20` để `screens.c` do EEZ sinh không phải sửa:

```
D:\Temp\lvfontgen\gen-fonts.cmd
```

Script nằm ngoài repo vì cần `lv_font_conv` (cài ở `D:\Temp\lvfontgen`).
Range: `0x20-0x7F,0xA0-0xFF,0x100-0x17F,0x1EA0-0x1EF9,0x2022,0x2192` →
411 glyph, FLASH +62 KB.

`CMakeLists.txt` loại **chỉ các file glyph** built-in
(`lv_font_montserrat_`, `lv_font_simsun_`, `lv_font_unscii_`,
`lv_font_source_han_sans_`) và giữ `lv_font.c` / `lv_font_fmt_txt.c` /
`lv_binfont_loader.c` — đó là engine font, thiếu sẽ lỗi link.

Output của `lv_font_conv` include `"lvgl/lvgl.h"` nhưng include path của
project là `third_party/lvgl`, nên phải đổi thành `#include "lvgl.h"`.

## 8. Xuất UI từ `.eez-project` ra C

`tools/eez/gen-h7-tft-ui.js` chỉ sinh **file thiết kế**
(`design.eez-project`), không sinh C. Bản `ui/src/ui/*.c` được **EEZ Studio
CLI** export:

```powershell
& "C:\Users\kimvi\AppData\Local\Programs\eezstudio\EEZ Studio.exe" --build-project <path>.eez-project
```

Hoặc qua MCP `eez-studio` (`D:/GitHub/eez-studio-mcp`, bridge
`127.0.0.1:17620`) — cần import extension
`eez-studio-mcp-extension-0.2.0.eez-extension` vào EEZ Studio trước, và bridge
phải đang listen.

**Quan trọng:** sửa text trong `screens.c` bằng tay là sai hướng — lần export
sau sẽ ghi đè. Nguồn đúng là `tools/eez/gen-h7-tft-ui.js` (sinh
`.eez-project`) rồi export lại.

## 9. Chỉ mục file

| File | Vai trò |
|---|---|
| `firmware/stm32h7/lv_conf.h` | cấu hình LVGL, `LV_MEM_SIZE` 64 KB |
| `Core/Inc/dma_buffer.h` | `DMA_BUFFER()` macro + `dma_buffer_is_dma_safe()` |
| `Core/Src/lv_port_disp.c` | `flush_cb`, `swap_rgb565_bytes()`, 2 draw buffer RAM_D1, bộ đếm chẩn đoán |
| `STM32H723xG_flash.ld` | section `.dma_buffer` → `RAM_D1` |
| `Core/Src/spi.c` | DMA1_Stream0 + NVIC cho DMA và SPI2 |
| `Core/Src/stm32h7xx_it.c` | `DMA1_Stream0_IRQHandler`, `SPI2_IRQHandler` |
| `tools/eez/gen-h7-tft-ui.js` | sinh `design.eez-project` (nguồn text + layout) |
| `ui/src/fonts/lv_font_montserrat_*.c` | font tiếng Việt, tên symbol như built-in |
| `ui/src/ui/screens.c` | widget tree do EEZ export (không sửa tay) |
