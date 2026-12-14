/**
 * @file tft_st7796.h
 * @brief Man hinh 3.5" ST7796U tren SPI2 + dieu khien chan dieu khien.
 *
 * Chan (xem docs/pinout-diagram.md va stm32h7.ioc):
 *   LCD_CS  PB12   LCD_RS (DC)  PD8
 *   LCD_RST PD9    LED (BL)     PD10
 *   SCK/MOSI/MISO: SPI2 (PB13/PB15/PB14) @ 12 MHz
 *
 * Ghi chu: ban truoc ghi SCK la PD3 — sai. `.ioc` va `spi.c` deu dung
 * PB13/PB14/PB15 (AF5). Neu doc comment cu ma cam day vao PD3 thi man hinh
 * khong bao gio nhan duoc lenh.
 *
 * Khong dung DMA: 320x480 RGB565 = 307 200 byte moi lan ve ca man. Thoi gian
 * tai 12 MHz ~ 205 ms — chi chap nhan khi ve lai toan bo, nen ta ve tung o
 * (moi o ~ 60x90 px = 10 800 byte ~ 7 ms).
 */
#ifndef TFT_ST7796_H
#define TFT_ST7796_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define TFT_W 320
#define TFT_H 480

/* Bang mau RGB565 dung trong UI, khong dung bang mau day du. */
#define TFT_BLACK   0x0000u
#define TFT_WHITE   0xFFFFu
#define TFT_GREEN   0x07E0u
#define TFT_RED     0xF800u
#define TFT_ORANGE  0xFD20u
#define TFT_GREY    0x8410u
#define TFT_DBLUE   0x0295u
#define TFT_CYAN    0x07FFu

/** Khoi tao: reset, init sequence, xoay man, bat den nen. */
bool tft_init(void);

/** Xoa toan man. */
void tft_fill(uint16_t color);

/** To hinh chu nhat dac. */
void tft_fill_rect(int x, int y, int w, int h, uint16_t color);

/** Ve khung chu nhat (do day 1 px). */
void tft_draw_rect(int x, int y, int w, int h, uint16_t color);

/**
 * Ve chuoi ASCII bang font 5x7.
 *
 * @param scale 1 = 5x7 px, 2 = 10x14 px, 3 = 15x21 px.
 * @return chieu rong da ve (px).
 */
int tft_draw_text(int x, int y, const char *text, uint16_t fg, uint16_t bg, uint8_t scale);

/** Bat/tat den nen. */
void tft_backlight(bool on);

#ifdef __cplusplus
}
#endif

#endif /* TFT_ST7796_H */
