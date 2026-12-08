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

/* ---- UART0 <-> STM32H7 (noi cheo TX/RX) --------------------------------- */
#define PIN_H7_TX GPIO_NUM_4  /**< S3 TX -> H7 PA10 (RXD) */
#define PIN_H7_RX GPIO_NUM_5  /**< S3 RX <- H7 PA9  (TXD) */
#define UART_H7 UART_NUM_0

/* ---- UART1 <-> ESP32-CAM (chi dung khi co day) ------------------------- */
#define PIN_CAM_TX GPIO_NUM_17 /**< S3 TX -> CAM GPIO15 (RX) */
#define PIN_CAM_RX GPIO_NUM_18 /**< S3 RX <- CAM GPIO14 (TX) */
#define UART_CAM UART_NUM_1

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
