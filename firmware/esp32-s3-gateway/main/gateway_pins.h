/**
 * @file gateway_pins.h
 * @brief Chan GPIO va hang so lien ket cua ESP32-S3 N16R8 — mot cho duy nhat.
 *
 * Nguon: docs/pinout-diagram.md muc "ESP32-S3 N16R8".
 *
 * Rang buoc phai giu:
 *   - KHONG dung GPIO26..37: flash + PSRAM octal chiem het.
 *   - KHONG dung strapping pins: 0, 3, 45, 46.
 *   - Console di qua USB-Serial-JTAG (GPIO19/20) nen ca 3 UART deu trong.
 */
#ifndef GATEWAY_PINS_H
#define GATEWAY_PINS_H

#include "driver/gpio.h"
#include "driver/uart.h"

#ifdef __cplusplus
extern "C" {
#endif

/* ---- Link H7: UART1 tren chan GPIO4/5 ----------------------------------- */
/*
 * VI SAO UART1 CHU KHONG PHAI UART0 (va van giu chan GPIO4/5):
 *
 * Board N16R8 cua phong demo chi co MOT cong USB-Serial = CH343 noi vao chan
 * UART0 mac dinh (GPIO43/44). Neu firmware remap UART0 sang GPIO4/5 cho link
 * H7 thi cong do CAM hoan toan: khong con duong doc log nao, va mot board
 * "boot duoc nhung khong bao gio bao online" tro thanh khong the chan doan.
 * Do that: ban dau S3 chi in ROM banner roi tat, trong khi CAM va broker deu
 * binh thuong.
 *
 * ESP32-S3 dinh tuyen UART qua GPIO matrix, nen UART1 co the dung dung chan
 * GPIO4/5 — DAY VAT LY KHONG DOI, chi khac so hieu peripheral. Doi lai, duong
 * UART1 du phong toi CAM bi bo (ESP-NOW la duong chinh, xem port_link_cam.c).
 */
#define PIN_H7_TX GPIO_NUM_4 /**< S3 TX -> H7 PA10 (RXD) */
#define PIN_H7_RX GPIO_NUM_5 /**< S3 RX <- H7 PA9  (TXD) */
#define UART_H7 UART_NUM_1

/* ---- ESP32-CAM: chi qua ESP-NOW ---------------------------------------- */
/*
 * Uu tien truoc day la "ca ESP-NOW lan UART1", nhung UART1 da bi link H7 muon
 * (xem tren: UART1 tren GPIO4/5 de UART0 con lam console). Doi lai, duong day
 * UART1 toi CAM bi bo; ESP-NOW la duong chinh va da chay that. Neu sau nay can
 * day vat ly toi CAM, doi `UART_CAM` sang UART2 va doi chan P4 sang chan khac
 * — nhung do la thay doi phan cung, khong phai sua code.
 */
#define UART_CAM UART_NUM_2 /**< khong dung; giu ten de bien dich */

/* ---- UART2 <-> ESP32-P4 ------------------------------------------------- */
#define PIN_P4_TX GPIO_NUM_8 /**< S3 TX -> P4 GPIO33 (RX) */
#define PIN_P4_RX GPIO_NUM_9 /**< S3 RX <- P4 GPIO32 (TX) */
#define UART_P4 UART_NUM_2

/* ---- ESP-NOW ------------------------------------------------------------ */
/*
 * ESP-NOW khong can chan rieng: no di qua radio Wi-Fi san co. Chi can S3 va
 * CAM cung kenh voi AP, nen `port_link_cam` ep kenh theo kenh thuc te cua
 * STA sau khi ket noi.
 */

#ifdef __cplusplus
}
#endif

#endif /* GATEWAY_PINS_H */
