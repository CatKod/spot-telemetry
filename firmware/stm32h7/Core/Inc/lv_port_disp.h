/**
 * @file lv_port_disp.h
 * @brief Port hien thi LVGL -> ST7796U (SPI2 + DMA1) cho STM32H723ZGT6.
 */
#ifndef LV_PORT_DISP_H
#define LV_PORT_DISP_H

#include "lvgl.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Khoi tao LVGL va dang ky display driver.
 *
 * PHAI goi SAU `tft_init()` (panel da duoc reset + init sequence xong) va SAU
 * `MX_SPI2_Init()`.
 *
 * Ve tick: dung HAL_GetTick() nen khong can TIM nao them.
 * Ve draw buffer: 2 x (320x24) RGB565 o RAM_D1 — xem Core/Inc/dma_buffer.h.
 */
void lv_port_disp_init(void);

/** Lay handle display (dung cho `lv_scr_load()` / debug). */
lv_display_t *lv_port_disp_get(void);

/**
 * Bo dem chan doan, doc bang ST-Link (SWD) ma khong dung debugger.
 *
 * Dung de chung minh dinh luong rang chi vung thay doi duoc day:
 *
 *   g_disp_flush_bytes_max   phai << 153 600 (ca man hinh 320x480x2)
 *   g_disp_fallback_count    phai = 0 neu DMA dung duoc
 *   g_disp_dma_error_count   phai = 0
 *   g_disp_stride_pad_count  phai = 0 (khac 0 => LVGL chen padding => xo cheo)
 *
 * Dia chi doc duoc tu `arm-none-eabi-nm build/Debug/stm32h7.elf | grep g_disp_`.
 */
extern volatile uint32_t g_disp_flush_count;
extern volatile uint32_t g_disp_flush_bytes_total;
extern volatile uint32_t g_disp_flush_bytes_max;
extern volatile uint32_t g_disp_fallback_count;
extern volatile uint32_t g_disp_dma_error_count;
extern volatile uint32_t g_disp_stride_pad_count;

#ifdef __cplusplus
}
#endif

#endif /* LV_PORT_DISP_H */
