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

## 6. Chỉ mục file

| File | Vai trò |
|---|---|
| `firmware/stm32h7/lv_conf.h` | cấu hình LVGL, `LV_MEM_SIZE` 64 KB |
| `Core/Inc/dma_buffer.h` | `DMA_BUFFER()` macro + `dma_buffer_is_dma_safe()` |
| `Core/Src/lv_port_disp.c` | `flush_cb`, 2 draw buffer RAM_D1, bộ đếm chẩn đoán |
| `STM32H723xG_flash.ld` | section `.dma_buffer` → `RAM_D1` |
| `Core/Src/spi.c` | DMA1_Stream0 + NVIC cho DMA và SPI2 |
| `Core/Src/stm32h7xx_it.c` | `DMA1_Stream0_IRQHandler`, `SPI2_IRQHandler` |
| `ui/src/ui/screens.c` | widget tree do EEZ sinh (không sửa tay) |
