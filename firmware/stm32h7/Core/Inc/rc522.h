/**
 * @file rc522.h
 * @brief Driver toi gian cho RC522 tren SPI1 (PA4 CS, PB0 RST) — 3.3V.
 *
 * Chi lam dung nhung gi he thong can: khoi tao, phat hien the, doc UID.
 * Khong ho tro ghi the, khong ho tro sector — khong co nhu cau trong de tai.
 *
 * SPI1 dat 3 MHz trong `stm32h7.ioc` (RC522 ho tro toi 10 MHz).
 */
#ifndef RC522_H
#define RC522_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * Contract `gate.event` gioi han `rfid_uid` o 16 ky tu hex (8 byte), nen
 * driver cat UID 10 byte xuong 8 byte thay vi gui chuoi khong hop le.
 */
#define RC522_UID_MAX 8           /**< byte UID toi da duoc gui di */
#define RC522_UID_HEX_LEN 21      /**< du cho 8 byte -> 16 hex + null */

/** Khoi tao: reset cung, cau hinh timer, antenna on. */
bool rc522_init(void);

/** Tra true neu co the trong vung tu truong (da chay REQA). */
bool rc522_card_present(void);

/**
 * Doc UID cua the dang co.
 *
 * @param out      Buffer nhan chuoi hex (>= RC522_UID_HEX_LEN).
 * @param out_len  Do dai buffer.
 * @return so byte UID (4/7/8), 0 neu khong co the hoac loi.
 */
int rc522_read_uid(char *out, size_t out_len);

/** Tat/bat antenna (tiet kiem dien, tranh nhieu khi khong can). */
void rc522_antenna(bool on);

/*
 * Chan doan — doc qua ST-Link hot-plug, khong can UART hay SWO.
 *
 * Ly do: board H7 khong noi SWO ra chan nao, va UART1 da nhuong het cho link
 * toi ESP32-S3 (xem `uart_link.c`), nen khong con duong log nao. Ba bien nay
 * duoc khai bao `volatile` de ton tai trong RAM sau khi build, va dia chi
 * lay tu `.elf`:
 *
 *     arm-none-eabi-nm --print-size --radix=x build/Debug/stm32h7.elf
 *         | Select-String g_rc522_
 *
 *     STM32_Programmer_CLI -c port=SWD mode=hotplug -r32 <addr> 3
 *
 * Cach doc:
 *   - `g_rc522_version`: 0x91/0x92 = RC522 that, 0x12 = clone tuong thich,
 *     0x00/0xFF = SPI khong thong (day/nguon/CS sai). 0 con lai = chua init.
 *   - `g_rc522_call_count` tang deu (moi ~800 ms khi dang chu dong quet) =
 *     vong lap song va dang goi driver. Dung yen = vong lap chet hoac
 *     `s_ready == false`.
 *   - `g_rc522_hit_count` tang = antenna + SPI OK va CO the trong tu truong.
 *     Khong tang du `call_count` tang = khong co the (hoac the hong / xa qua).
 */
extern volatile uint8_t g_rc522_version;
extern volatile uint32_t g_rc522_call_count;
extern volatile uint32_t g_rc522_hit_count;

/*
 * Round-trip SPI: doc lai ba thanh ghi cau hinh ngay sau khi ghi.
 * Khop het (0x3D / 0x8D / 0x40) = duong SPI dung tung bit.
 */
extern volatile uint8_t g_rc522_rt_mode;
extern volatile uint8_t g_rc522_rt_tmode;
extern volatile uint8_t g_rc522_rt_txask;
/** TxControlReg sau khi bat antenna — phai la 0x03 (bit 0,1 = RF on ca 2 kenh). */
extern volatile uint8_t g_rc522_rt_txctrl;

/*
 * Trang thai cua lan `transceive` gan nhat + dem ly do that bai.
 * Dung khi `g_rc522_hit_count` dung yen du the da dat tren dau doc.
 */
extern volatile uint8_t g_rc522_dbg_cmd;
extern volatile uint8_t g_rc522_dbg_irq;
extern volatile uint8_t g_rc522_dbg_err;
extern volatile uint8_t g_rc522_dbg_fifo;
extern volatile uint32_t g_rc522_tx_count;
extern volatile uint32_t g_rc522_tx_fail_no_irq;
extern volatile uint32_t g_rc522_tx_fail_error;

#ifdef __cplusplus
}
#endif

#endif /* RC522_H */
