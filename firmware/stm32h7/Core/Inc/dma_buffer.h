/**
 * @file dma_buffer.h
 * @brief Dat buffer cho DMA vao RAM_D1 — vung duy nhat DMA1/DMA2 cua H7 thay duoc.
 *
 * =====================================================================
 *  RANG BUOC PHAN CUNG — DOC KY TRUOC KHI DUNG
 * =====================================================================
 *
 * Tren STM32H7, DMA1 va DMA2 KHONG truy cap duoc DTCMRAM (0x20000000) cung
 * nhu ITCMRAM (0x00000000). Chung chi thay:
 *
 *   RAM_D1   0x24000000  320 KB   <-- dung vung nay
 *   RAM_D2   0x30000000   32 KB   (thuong cap cho peripheral)
 *   RAM_D3   0x38000000   16 KB
 *   FLASH    0x08000000
 *
 * Linker script `STM32H723xG_flash.ld` dat `.data`, `.bss`, stack va heap vao
 * DTCMRAM. Vi vay:
 *
 *   uint8_t buf[1024];              // <-- SAI: DMA ghi 0 / khong ghi gi
 *   static uint8_t buf[1024];       // <-- SAI: cung nam trong .bss (DTCMRAM)
 *   DMA_BUFFER(uint8_t, buf, 1024); // <-- DUNG: nam trong .dma_buffer (RAM_D1)
 *
 * Trieu chung khi dat sai: man hinh chi ve duoc mot phan, hoac ra nhieu hat,
 * hoac SPI transmit timeout. Khong co hard fault — day la loi im lang, nen
 * ST-Link khong chi ra duoc. Cach kiem: doc dia chi symbol bang
 * `arm-none-eabi-nm`, byte cao phai la 0x24 (RAM_D1), KHONG phai 0x20.
 *
 * Cach dung:
 *
 *   #include "dma_buffer.h"
 *
 *   DMA_BUFFER(uint8_t, dma_tx_buf, 16 * 1024);
 *
 * Neu can co lap trinh vien kiem: dung `dma_buffer_is_dma_safe(ptr)`.
 */
#ifndef DMA_BUFFER_H
#define DMA_BUFFER_H

#include <stdbool.h>
#include <stdint.h>

/**
 * Khai bao buffer nam o RAM_D1 (DMA-safe), canh 32 byte.
 *
 * @param type  Kieu phan tu (uint8_t, uint16_t, ...).
 * @param name  Ten bien.
 * @param count So phan tu.
 */
#define DMA_BUFFER(type, name, count) \
    __attribute__((section(".dma_buffer"), aligned(32))) type name[count]

/** Khoang dia chi hop le cua RAM_D1, lay tu linker script. */
extern uint8_t __dma_buffer_start[];
extern uint8_t __dma_buffer_end[];

/**
 * Kiem tra con tro co nam trong vung DMA-safe khong.
 *
 * Dung khi debug: goi truoc `HAL_SPI_Transmit_DMA()`, neu tra ve false thi
 * buffer dang nam o DTCMRAM va DMA se hong.
 *
 * O che do release ham nay duoc inline va tra ve true (khong ton chu ky) —
 * xem `NDEBUG`.
 */
static inline bool dma_buffer_is_dma_safe(const void *ptr, uint32_t len) {
#if defined(NDEBUG)
    (void)ptr;
    (void)len;
    return true;
#else
    if (ptr == NULL) {
        return false;
    }
    uintptr_t start = (uintptr_t)__dma_buffer_start;
    uintptr_t end = (uintptr_t)__dma_buffer_end;
    uintptr_t p = (uintptr_t)ptr;
    if (p < start || p >= end) {
        return false;
    }
    if (len > (uint32_t)(end - p)) {
        return false;
    }
    return true;
#endif
}

#endif /* DMA_BUFFER_H */
