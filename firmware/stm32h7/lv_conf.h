/**
 * @file lv_conf.h
 * @brief Cau hinh LVGL 9.2.2 cho STM32H723ZGT6 + man 3.5" ST7796U (SPI2 + DMA).
 *
 * RANG BUOC PHAN CUNG QUAN TRONG NHAT — doc truoc khi sua bat ky tham so bo nho:
 *
 *   DMA1/DMA2 cua STM32H7 KHONG truy cap duoc DTCMRAM (0x20000000).
 *   Linker script `STM32H723xG_flash.ld` dat .data/.bss/.bss vao DTCMRAM, nen
 *   BAT KY buffer nao dua cho HAL_SPI_Transmit_DMA() deu phai nam o
 *   RAM_D1 (0x24000000) — vung duy nhat ca CPU len DMA deu thay.
 *
 *   Cach lam: moi vung dem ve nam trong struct duoc dat vao section
 *   `.dma_buffer` (xem `Core/Inc/dma_buffer.h` va `STM32H723xG_flash.ld`).
 *   Neu dat buffer tren stack hoac bien `static` thuong, DMA se ghi 0 hoac
 *   fault — hien tuong: man hinh nhieu hat / chi ve duoc nua man.
 *
 * Khong dung LV_USE_OS: app chay vong lap don gian, tick tu HAL_GetTick().
 */
#ifndef LV_CONF_H
#define LV_CONF_H

#include <stdint.h>

/*==================== COLOR SETTINGS ====================*/
/* 16-bit RGB565, khop COLMOD=0x55 cua ST7796. */
#define LV_COLOR_DEPTH 16

/*==================== MEMORY SETTINGS ====================*/
#define LV_USE_STDLIB_MALLOC LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_STRING LV_STDLIB_BUILTIN
#define LV_USE_STDLIB_SPRINTF LV_STDLIB_BUILTIN

/*
 * 64 KB: du cho 2 screen + widget tree cua EEZ design.
 *
 * Doi tu 24 KB -> 64 KB sau khi do thuc te: dashboard (2 screen, 41 widget
 * top-level + 10 o do con) can nhieu hon 24 KB, va khi `lv_realloc()` trong
 * `get_local_style()` that bai thi LVGL ghi vao `obj->styles == NULL`, sinh
 * MemManage fault (CFSR DACCVIOL, MMFAR rac).
 *
 * Heap nam trong DTCMRAM (`work_mem_int` la bien static) — chi CPU doc/ghi,
 * nen vi tri nay khong anh huong DMA. Chi draw buffer phai o RAM_D1.
 */
#define LV_MEM_SIZE (64 * 1024U)

#define LV_MEM_BUF_MAX_NUM 16

/*==================== HAL SETTINGS ====================*/
#define LV_DEF_REFR_PERIOD 30
#define LV_DPI_DEF 130

/*==================== OPERATING SYSTEM ====================*/
#define LV_USE_OS LV_OS_NONE

/*==================== RENDERING ====================*/
/*
 * LV_DRAW_BUF_STRIDE_ALIGN = 2 — KHONG PHAI 4. Day la ban va cho loi "xo
 * cheo" (diagonal shearing) tren board, khong phai cau hinh cho dep.
 *
 * =====================================================================
 *  CO CHE GAY LOI (doc trong ma nguon LVGL 9.2.2, khong suy doan)
 * =====================================================================
 *
 * `lv_draw_buf_width_to_stride()` (src/draw/lv_draw_buf.c:623) tinh:
 *
 *     width_byte = w * bpp / 8;
 *     stride     = LV_ROUND_UP(width_byte, LV_DRAW_BUF_STRIDE_ALIGN);
 *
 * Voi RGB565 (2 byte/pixel):
 *   w chan  -> w*2 chia het 4 -> stride = w*2        -> KHONG padding
 *   w le    -> w*2 = 4k+2     -> stride = w*2 + 2    -> PADDING 2 byte moi dong
 *
 * LVGL ve vao buffer theo `stride`, tuc moi dong cach nhau `stride` byte.
 * Nhung `disp_flush()` cu gui lien mach `w*h*2` byte — no khong biet co
 * padding. Ket qua: dong thu i bi day lech `i*2` byte -> hinh bi truot cheo
 * sang phai, dung nhu quan sat tren man hinh.
 *
 * Trieu chung khop chinh xac: vung TINH (mot lan ve, rong chan 296/268 px)
 * dung thang; vung DONG (LVGL gop nhieu dirty-rect thanh hinh chu nhat rong
 * LE) bi xo cheo — label "10 / 10", khung "CỔNG: ĐÓNG", chu "Có xe" cua o 04
 * tran sang o 05.
 *
 * Voi ALIGN = 2 thi `w*2` LUON la boi so cua 2 -> stride luon = w*2 -> khong
 * bao gio co padding. `disp_flush()` van giu them nhanh kiem tra stride de
 * bao ve khoi regression neu ai doi gia tri nay sau nay.
 */
#define LV_DRAW_BUF_STRIDE_ALIGN 2
#define LV_DRAW_BUF_ALIGN 4
#define LV_USE_DRAW_SW 1
#define LV_DRAW_SW_SUPPORT_RGB565 1
#define LV_DRAW_SW_SUPPORT_RGB888 1
#define LV_DRAW_SW_SUPPORT_XRGB8888 1
#define LV_DRAW_SW_SUPPORT_ARGB8888 1
#define LV_DRAW_SW_SUPPORT_L8 1
#define LV_DRAW_SW_SUPPORT_AL88 1
#define LV_DRAW_SW_COMPLEX 1

/*
 * KHONG co LV_DRAW_SW_SUPPORT_RGB565_SWAPPED.
 *
 * LVGL 9.2.2 khong co `LV_COLOR_FORMAT_RGB565_SWAPPED` (chi co RGB565 = 0x12
 * trong lv_color.h). Vi vay khong the khai bao dinh dang "da swap" o day; viec
 * doi thu tu byte phai lam bang tay trong flush_cb — xem
 * `Core/Src/lv_port_disp.c`, ham `swap_rgb565_bytes()`.
 */

/*==================== LOGGING ====================*/
#define LV_USE_ASSERT_NULL 1
#define LV_USE_ASSERT_MALLOC 1
#define LV_USE_ASSERT_OBJ 1
#define LV_USE_ASSERT_STYLE 1

/* Bat log de assert in ra UART thay vi im lang. */
#define LV_USE_LOG 1
#define LV_LOG_LEVEL LV_LOG_LEVEL_WARN
#define LV_LOG_PRINTF 1

/*==================== PERIPHERALS ====================*/
#define LV_USE_SYSMON 0
#define LV_USE_PROFILER 0
#define LV_USE_MEM_MONITOR 0

/*==================== WIDGETS ====================*/
/*
 * KHONG TAT widget bang macro.
 *
 * LVGL 9.2.2 co rang buoc cheo: `font/lv_font_fmt_txt.h` include
 * `widgets/animimage/lv_animimage.h` va `widgets/calendar/lv_calendar_header_dropdown.h`,
 * hai header nay co `#error` neu LV_USE_IMAGE / LV_USE_DROPDOWN = 0. Vi vay
 * tat widget khong tiet kiem duoc flash — no chi lam build fail.
 *
 * Cac file widget da bi loai o muc CMake (xem CMakeLists.txt: LVGL_EXCLUDED_DIRS),
 * va linker dung -ffunction-sections + --gc-sections nen widget khong dung
 * van bi cat khoi .elf. Do do de mac dinh (bat) la cach dung.
 */
#define LV_USE_IMAGE 1
#define LV_USE_DROPDOWN 1

/*==================== THEMES ====================*/
#define LV_USE_THEME_DEFAULT 1
#define LV_THEME_DEFAULT_DARK 0
#define LV_THEME_DEFAULT_GROW 1
#define LV_THEME_DEFAULT_TRANSITION_TIME 80

#define LV_USE_THEME_SIMPLE 0
#define LV_USE_THEME_MONO 0

/*==================== LAYOUTS ====================*/
#define LV_USE_FLEX 1
#define LV_USE_GRID 1

/*==================== FONTS ====================*/
/*
 * EEZ design dung MONTSERRAT_14/16/20. Bat dung 3 co nay — moi co ~2.6 KB
 * flash o 4bpp. Font 14 la default.
 */
#define LV_FONT_MONTSERRAT_14 1
#define LV_FONT_MONTSERRAT_16 1
#define LV_FONT_MONTSERRAT_20 1

#define LV_FONT_DEFAULT &lv_font_montserrat_14

#define LV_FONT_MONTSERRAT_8 0
#define LV_FONT_MONTSERRAT_10 0
#define LV_FONT_MONTSERRAT_12 0
#define LV_FONT_MONTSERRAT_18 0
#define LV_FONT_MONTSERRAT_22 0
#define LV_FONT_MONTSERRAT_24 0
#define LV_FONT_MONTSERRAT_26 0
#define LV_FONT_MONTSERRAT_28 0
#define LV_FONT_MONTSERRAT_30 0
#define LV_FONT_MONTSERRAT_32 0
#define LV_FONT_MONTSERRAT_34 0
#define LV_FONT_MONTSERRAT_36 0
#define LV_FONT_MONTSERRAT_38 0
#define LV_FONT_MONTSERRAT_40 0
#define LV_FONT_MONTSERRAT_42 0
#define LV_FONT_MONTSERRAT_44 0
#define LV_FONT_MONTSERRAT_46 0
#define LV_FONT_MONTSERRAT_48 0
#define LV_FONT_UNSCII_8 0
#define LV_FONT_UNSCII_16 0
#define LV_FONT_SIMSUN_14_CJK 0
#define LV_FONT_SOURCE_HAN_SANS_SC_14_CJK 0
#define LV_FONT_CUSTOM_DECLARE

/*==================== OTHERS ====================*/
#define LV_USE_SNAPSHOT 0
#define LV_USE_MONKEY 0
#define LV_USE_GRIDNAV 0
#define LV_USE_FRAGMENT 0
#define LV_USE_IMGFONT 0
#define LV_USE_OBSERVER 0

#endif /* LV_CONF_H */
