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

#ifdef __cplusplus
}
#endif

#endif /* RC522_H */
