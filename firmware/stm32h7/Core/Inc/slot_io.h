/**
 * @file slot_io.h
 * @brief Doc 10 cam bien IR thanh 1 mask — lop port HAL cho STM32H7.
 *
 * Mapping chan theo `docs/pinout-diagram.md` va `stm32h7.ioc`, gom theo dung
 * header vat ly de cam 2 giac Dupont 5-pin lien:
 *
 *   Bo 1 (o 1-5):  PG14(o1) PG12(o2) PG10(o3) PD7(o4) PD5(o5)
 *   Bo 2 (o 6-10): PG15(o6) PG13(o7) PG11(o8) PG9(o9) PD6(o10)
 *
 * Cam bien do line thuong xuat muc THAP khi co vat can. Mot so module lai xuat
 * muc CAO, nen chieu duoc chon bang SLOT_IO_ACTIVE_LOW de chi phai sua 1 cho.
 */
#ifndef SLOT_IO_H
#define SLOT_IO_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "parking_core.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * 1 = cam bien keo xuong thap khi co xe.
 * 0 = cam bien keo len cao khi co xe.
 *
 * Do thuc te tren bo do line dang dung (2026-12-14): muc THAP = o TRONG,
 * muc CAO = CO XE. Bang chung doc bang ST-Link khi 2 o co xe, 8 o trong:
 *   GPIOG->IDR = 0x00005000 -> PG14(o1)=1, PG12(o2)=1, con lai 0
 *   GPIOD->IDR = 0x00000700 -> PD7(o4)=0, PD5(o5)=0, PD6(o10)=0
 * Hai o co xe la muc CAO, tam o trong la muc THAP. Vi vay phai de 0.
 *
 * Truoc day dat 1 khien 8 o trong bao FULL va 2 o co xe bao FREE — dung
 * trieu chung "nguoc".
 */
#ifndef SLOT_IO_ACTIVE_LOW
#define SLOT_IO_ACTIVE_LOW 0
#endif

/** Doc trang thai 10 cam bien va ghi vao `state`. */
void slot_io_read(parking_state_t *state);

/**
 * Doc nhanh thanh mask 10 ky tu '0'/'1'.
 * @param out  Buffer >= 11 byte.
 */
void slot_io_mask(char *out, size_t out_len);

/**
 * Ban do chan cho tung o (1..10) — dung cho test va cho chan doan tren man hinh.
 * Tra ve GPIO port + pin, hoac NULL neu o ngoai 1..10.
 */
typedef struct {
    void *port;
    uint16_t pin;
} slot_pin_t;

/** Lay chan cua o `slot` (1..10). Tra ve false neu slot ngoai mien. */
bool slot_io_pin(int slot, slot_pin_t *out);

#ifdef __cplusplus
}
#endif

#endif /* SLOT_IO_H */
