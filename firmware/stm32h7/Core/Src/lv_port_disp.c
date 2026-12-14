/**
 * @file lv_port_disp.c
 * @brief Port hien thi LVGL 9.2.2 -> ST7796U tren SPI2 qua DMA1.
 *
 * =====================================================================
 *  VI SAO CHI VE LAI PHAN THAY DOI (partial refresh)
 * =====================================================================
 *
 * Cach ngay tho la sau moi frame gui ca 320x480 = 153 600 byte. O 12 MHz
 * (SPI2 hien tai) do la ~102 ms chi de day byte, chua tinh thoi gian ve.
 * Voi UI tinh (dashboard cap nhat 1 lan/giay) thi 99% byte gui di la khong
 * doi — lap lai dung anh cu.
 *
 * LVGL 9 da lam san viec tinh vung thay doi: no duyet cay widget, so sanh
 * vung bi invalidate, va gom thanh cac hinh chu nhat khong giao nhau
 * (`lv_display_get_invalidated_areas`). Nhiem vu cua port nay la nhan
 * `flush_cb` cho TUNG hinh chu nhat do va chi day dung vung ay qua SPI.
 *
 * He qua: thay doi 1 o do (54x82 px) chi ton ~8 856 byte thay vi 153 600 —
 * nhanh hon ~17 lan, va khong chan CPU lau.
 *
 * =====================================================================
 *  RANG BUOC: draw buffer PHAI o RAM_D1
 * =====================================================================
 *
 * DMA1 khong doc duoc DTCMRAM (0x20000000). Draw buffer duoc khai bao bang
 * macro DMA_BUFFER() nen nam trong section `.dma_buffer` -> RAM_D1
 * (0x24000000). Xem `Core/Inc/dma_buffer.h`. Dat sai => man hinh nhieu hat
 * hoac khong ve gi, va khong co hard fault de chi ra loi.
 *
 * Kich thuoc buffer: 320 x 24 px RGB565 = 15 360 byte x 2 buffer (double
 * buffer) = 30 720 byte. Chon 24 dong vi:
 *   - du lon de DMA chay dai (giam overhead moi lan goi)
 *   - du nho de vua RAM_D1 va de LVGL chia vung lon thanh it manh
 */

#include "lv_port_disp.h"

#include <stdio.h>
#include <string.h>

#include "dma_buffer.h"
#include "main.h"
#include "spi.h"
#include "tft_st7796.h"

/*
 * LVGL assert/log -> UART van ban, de doc duoc bang terminal.
 *
 * Chi co tac dung khi LV_USE_LOG=1 (xem lv_conf.h). `main.c` da co `printf`
 * retarget qua UART3/ST-Link VCP.
 */
#if LV_USE_LOG
static void lv_log_to_uart(lv_log_level_t level, const char *buf) {
    (void)level;
    (void)fputs(buf, stdout);
}
#endif

#define DISP_HOR_RES 320
#define DISP_VER_RES 480

/* 320 x 24 x 2 byte = 15 360 B. Hai buffer = 30 720 B trong RAM_D1. */
#define DISP_BUF_LINES 24
#define DISP_BUF_BYTES (DISP_HOR_RES * DISP_BUF_LINES * 2)

/*
 * Hai draw buffer quay vong. LVGL ve vao buffer A trong khi DMA day buffer B.
 * Ca hai phai o RAM_D1.
 */
DMA_BUFFER(uint8_t, s_draw_buf_1, DISP_BUF_BYTES);
DMA_BUFFER(uint8_t, s_draw_buf_2, DISP_BUF_BYTES);

static lv_display_t *s_disp;
static volatile bool s_dma_busy;

/* Doi thu tu byte RGB565 — dinh nghia o cuoi file, khai bao truoc de
 * `disp_flush()` dung duoc. Xem giai thich day du o phan dinh nghia. */
static void swap_rgb565_bytes(uint8_t *buf, uint32_t bytes);

/*
 * Bo dem chan doan — doc bang ST-Link (xem `docs/` hoac lenh trong bao cao).
 *
 * Muc dich: chung minh dinh luong rang `flush_cb` CHI day vung thay doi, chu
 * khong phai ca man hinh. Neu `flush_max_bytes` ~153 600 thi partial refresh
 * khong hoat dong (vd LVGL dang o FULL render mode).
 *
 * `volatile` + khong `static const` de trinh bien dich khong toi uu mat.
 */
volatile uint32_t g_disp_flush_count;
volatile uint32_t g_disp_flush_bytes_total;
volatile uint32_t g_disp_flush_bytes_max;
volatile uint32_t g_disp_fallback_count;
volatile uint32_t g_disp_dma_error_count;
/*
 * Dem so lan phai gui theo tung dong vi LVGL chen padding (stride > w*2).
 * Binh thuong PHAI LA 0 — khac 0 nghia la `LV_DRAW_BUF_STRIDE_ALIGN` trong
 * `lv_conf.h` dang lam tron len va duong DMA thang bi bo qua (vẫn đúng màu
 * nhưng chậm hơn nhiều).
 */
volatile uint32_t g_disp_stride_pad_count;
/*
 * Dem so lan HAL bao underrun/OVR tren SPI2 trong luc day pixel.
 *
 * Tren H7, FIFO threshold qua cao + DMA grant tre (do CPU chiem bus AXI)
 * lam SPI het du lieu giua burst: TXDR rong, SPI gui them mot vai bit 0 hoac
 * lap lai byte cu. Panel nhan sai vai pixel o giua dong — dung hien tuong
 * "vet gach ngang cat qua chu". PHAI LA 0; khac 0 nghia la FIFO threshold
 * can ha xuong (xem `SPI_FIFO_THRESHOLD_..` trong `spi.c`).
 */
volatile uint32_t g_disp_spi_underrun_count;

/* Vung pixel hien tai cua LVGL (da cat theo man). */
static int32_t s_area_x1;
static int32_t s_area_y1;
static int32_t s_area_x2;
static int32_t s_area_y2;

/*
 * DMA hoan tat: nha CS va danh dau ranh, de flush_cb ke tiep biet duong gui.
 *
 * Duoc goi trong ngu canh interrupt nen KHONG duoc goi ham LVGL nao.
 *
 * Day la weak callback cua HAL (`HAL_SPI_TxCpltCallback`), khong phai
 * `HAL_SPI_RegisterCallback` — project nay khong bat
 * `USE_HAL_SPI_REGISTER_CALLBACKS` trong stm32h7xx_hal_conf.h, nen API dang
 * ky dong khong ton tai. Override weak callback la cach dung o day.
 */
static void spi_dma_done(SPI_HandleTypeDef *hspi) {
    if (hspi->Instance != SPI2) {
        return;
    }
    /*
     * Dem underrun (UDR) / overrun (OVR). HAL da xu ly flag truoc khi goi
     * callback, nhung `ErrorCode` con nguyen — doc duoc o day.
     */
    if ((hspi->ErrorCode & (HAL_SPI_ERROR_UDR | HAL_SPI_ERROR_OVR)) != 0u) {
        g_disp_spi_underrun_count++;
    }
    HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
    s_dma_busy = false;
    lv_display_flush_ready(s_disp);
}

/* HAL goi ham nay khi DMA TX xong. */
void HAL_SPI_TxCpltCallback(SPI_HandleTypeDef *hspi) { spi_dma_done(hspi); }

/* Loi bus/overrun: van phai nha CS va danh thuc LVGL, neu khong treo cung. */
void HAL_SPI_ErrorCallback(SPI_HandleTypeDef *hspi) { spi_dma_done(hspi); }

/*
 * flush_cb — LVGL goi ham nay cho MOI vung can ve lai.
 *
 * `px_map` la vung pixel RGB565 (little-endian) kich thuoc
 * (x2-x1+1) * (y2-y1+1) * 2 byte. Ta:
 *   1. mo cua so ghi dung vung do (CASET/RASET/RAMWR, CS giu thap)
 *   2. day pixel bang DMA
 *   3. cho DMA xong roi moi nha CS
 *
 * `lv_display_flush_ready()` duoc goi trong callback DMA, KHONG phai o day —
 * neu goi ngay thi LVGL se ghi de buffer trong khi DMA con dang doc.
 */
static void disp_flush(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    (void)disp;

    if (area->x2 < 0 || area->y2 < 0 || area->x1 >= DISP_HOR_RES || area->y1 >= DISP_VER_RES) {
        lv_display_flush_ready(s_disp);
        return;
    }

    s_area_x1 = area->x1;
    s_area_y1 = area->y1;
    s_area_x2 = area->x2;
    s_area_y2 = area->y2;

    /*
     * Cho lan DMA truoc xong. Binh thuong LVGL da dam bao dieu nay qua
     * flush_ready, nhung giu day nhu mot chan an toan: neu DMA treo (loi
     * bus), khong duoc ghi de buffer dang duoc doc.
     */
    uint32_t guard = 0;
    while (s_dma_busy) {
        if (++guard > 2000000u) {
            /* DMA treo: huy va nha CS de khong khoa cung bus. */
            (void)HAL_SPI_Abort(&hspi2);
            HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
            s_dma_busy = false;
            break;
        }
    }

    /*
     * Doi thu tu byte TRUOC moi duong gui: ST7796 (COLMOD 0x55) nhan byte
     * cao truoc, LVGL luu little-endian. Dat o day (khong phai sau nhanh
     * fallback) de ca duong DMA lan duong polling deu dung mau.
     * Xem `swap_rgb565_bytes()` o dau file.
     */
    uint32_t len = (uint32_t)((area->x2 - area->x1 + 1) * (area->y2 - area->y1 + 1) * 2);
    swap_rgb565_bytes(px_map, len);

    /*
     * =====================================================================
     *  Barrier bo nho TRUOC khi DMA doc buffer
     * =====================================================================
     *
     * D-Cache L1 hien dang TAT (khong co `SCB_EnableDCache()` trong project,
     * MPU region 0 dat `NOT_CACHEABLE`), nen `SCB_CleanDCache_by_Addr()`
     * khong can va cung khong co tac dung — goi vao chi ton chu ky vo ich.
     *
     * Nhung barrier van can: `-O2` duoc phep giu `swap_rgb565_bytes()` trong
     * thanh ghi va ghi lai RAM sau khi `HAL_SPI_Transmit_DMA()` da tra ve,
     * hoac reorder vong ghi so voi lenh khoi dong DMA. `__DSB()` bao dam
     * toan bo store da ra den SRAM truoc khi DMA duoc phep doc.
     *
     * Neu sau nay ai bat D-Cache (them `SCB_EnableDCache()` + MPU cacheable
     * cho RAM_D1), phai them ngay:
     *
     *     SCB_CleanDCache_by_Addr((uint32_t *)px_map, (int32_t)((len + 31u) & ~31u));
     *
     * ngay tai day — TRUOC `__DSB()`. `px_map` da duoc `DMA_BUFFER` canh
     * 32 byte nen `px_map & 31 == 0`, va vung clean lam tron len 32 byte
     * khong cham cache line cua buffer kia (hai buffer cach nhau 15 360 B,
     * la boi so cua 32).
     */
    __DSB();

    if (!dma_buffer_is_dma_safe(px_map, len)) {
        /*
         * Buffer khong o RAM_D1 => DMA khong doc duoc. Day la loi cau hinh
         * nghiem trong; ve bang polling de man hinh van dung thay vi hong
         * hoan toan, va bao qua debugger.
         */
        g_disp_fallback_count++;
        tft_blit_area((int)s_area_x1, (int)s_area_y1, (int)(s_area_x2 - s_area_x1 + 1),
                      (int)(s_area_y2 - s_area_y1 + 1), px_map);
        lv_display_flush_ready(s_disp);
        return;
    }

    /*
     * Chan cuoi chong "xo cheo": LVGL co the chen PADDING vao cuoi moi dong
     * khi `header.stride > w * 2` (xem `lv_draw_buf_width_to_stride()`).
     * `lv_conf.h` da dat `LV_DRAW_BUF_STRIDE_ALIGN 2` nen stride luon = w*2;
     * giu nhanh nay de neu ai doi ALIGN thi man hinh van dung thay vi xo
     * cheo trong im lang.
     */
    {
        uint32_t area_w = (uint32_t)(area->x2 - area->x1 + 1);
        uint32_t area_h = (uint32_t)(area->y2 - area->y1 + 1);
        uint32_t stride = lv_draw_buf_width_to_stride(area_w, LV_COLOR_FORMAT_RGB565);
        if (stride != area_w * 2u) {
            g_disp_stride_pad_count++;
            for (uint32_t row = 0; row < area_h; row++) {
                tft_blit_area((int)s_area_x1, (int)s_area_y1 + (int)row, (int)area_w, 1,
                              px_map + (size_t)row * stride);
            }
            g_disp_flush_count++;
            lv_display_flush_ready(s_disp);
            return;
        }
    }

    /* Mo cua so ghi, CS giu THAP khi ham nay tra ve. */
    tft_begin_write_area((int)s_area_x1, (int)s_area_y1, (int)(s_area_x2 - s_area_x1 + 1),
                         (int)(s_area_y2 - s_area_y1 + 1));

    /* Do dinh luong: bao nhieu byte thuc su gui cho panel. */
    g_disp_flush_count++;
    g_disp_flush_bytes_total += len;
    if (len > g_disp_flush_bytes_max) {
        g_disp_flush_bytes_max = len;
    }

    s_dma_busy = true;
    if (HAL_SPI_Transmit_DMA(&hspi2, px_map, (uint16_t)len) != HAL_OK) {
        /* DMA khong khoi dong duoc: nha CS va ve bang polling. */
        HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET);
        s_dma_busy = false;
        g_disp_dma_error_count++;
        tft_blit_area((int)s_area_x1, (int)s_area_y1, (int)(s_area_x2 - s_area_x1 + 1),
                      (int)(s_area_y2 - s_area_y1 + 1), px_map);
        lv_display_flush_ready(s_disp);
    }
}

/** Tick cho LVGL lay tu HAL_GetTick() — khong can timer rieng. */
static uint32_t disp_tick(void) { return HAL_GetTick(); }

/*
 * Doi thu tu 2 byte cua moi pixel RGB565, TAI CHO tren buffer.
 *
 * =====================================================================
 *  VI SAO CAN — day la loi da nhin thay tren board, khong phai phong doan
 * =====================================================================
 *
 * LVGL luu RGB565 dang little-endian: `lv_color_t` la 2 byte
 * {lo, hi} trong bo nho CPU (Cortex-M7 little-endian).
 *
 * ST7796 o COLMOD=0x55 (16 bit/pixel) nhan byte CAO truoc: byte dau tien cua
 * moi pixel la 5 bit do + 3 bit dau cua green.
 *
 * Vi vay phai gui {hi, lo}. Neu gui nguyen {lo, hi} thi moi pixel bi dao
 * kenh. Do lai tren board (khong suy doan):
 *
 *   thiet ke #ef4444 (do "Co xe")   rgb565=0xEA28 -> swap 0x28EA -> rgb(40,28,80)    xanh navy
 *   thiet ke #10b981 (vien xanh la) rgb565=0x15D0 -> swap 0xD015 -> rgb(208,0,168)   hong canh sen
 *   thiet ke #ecfdf5 (nen o trong)  rgb565=0xEFFE -> swap 0xFEAF -> rgb(248,220,120) vang kem
 *
 * Ca ba deu khop chinh xac voi anh chup man hinh that: o "Co xe" hien xanh
 * duong, vien o hien hong, nen o hien vang kem. Doi thu tu byte sua ca ba.
 *
 * Ham nay chay o muc CPU tren vung nho (khong dung DMA) — 15 360 byte mat
 * khoang 60 us o 480 MHz, nho hon nhieu so voi 10 ms de day qua SPI.
 */
static void swap_rgb565_bytes(uint8_t *buf, uint32_t bytes) {
    for (uint32_t i = 0; i + 1u < bytes; i += 2u) {
        uint8_t lo = buf[i];
        buf[i] = buf[i + 1u];
        buf[i + 1u] = lo;
    }
}

void lv_port_disp_init(void) {
    lv_init();

#if LV_USE_LOG
    lv_log_register_print_cb(lv_log_to_uart);
#endif

    lv_tick_set_cb(disp_tick);

    s_disp = lv_display_create(DISP_HOR_RES, DISP_VER_RES);

    /*
     * RGB565, 2 byte/pixel. LVGL 9.2 dat render mode qua
     * lv_display_set_color_format(); mau BGR/RGB xu ly o MADCTL cua panel
     * (0x48 da co bit BGR) nen o day chi khai bao dinh dang bo nho.
     */
    lv_display_set_color_format(s_disp, LV_COLOR_FORMAT_RGB565);

    lv_display_set_flush_cb(s_disp, disp_flush);

    /*
     * Hai buffer, moi cai 320x24. LV_DISPLAY_RENDER_MODE_PARTIAL cho phep
     * LVGL ve tung manh — day chinh la co che "chi ve phan thay doi".
     */
    lv_display_set_buffers(s_disp, s_draw_buf_1, s_draw_buf_2, DISP_BUF_BYTES,
                           LV_DISPLAY_RENDER_MODE_PARTIAL);

    /*
     * Khong can dang ky callback: `HAL_SPI_TxCpltCallback()` o dau file da la
     * weak callback cua HAL va duoc goi tu `HAL_DMA_IRQHandler()`. Xem
     * `DMA1_Stream0_IRQHandler()` trong `stm32h7xx_it.c`.
     */
}

lv_display_t *lv_port_disp_get(void) { return s_disp; }
