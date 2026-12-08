/**
 * @file port_link_h7.c
 * @brief UART0 <-> STM32H7 — lop mong tren `port_uart`.
 *
 * Tach rieng khoi `port_uart` de app_gateway khong phai biet so hieu UART, va
 * de sau nay doi chan chi sua 1 file.
 */

#include "port_link_h7.h"

#include "gateway_pins.h"
#include "port_uart.h"

bool port_link_h7_init(void) {
    const port_uart_config_t cfg = {
        .port = UART_H7,
        .tx_pin = PIN_H7_TX,
        .rx_pin = PIN_H7_RX,
        .name = "h7",
    };
    return port_uart_start(&cfg);
}

bool port_link_h7_poll(ndjson_frame_t *out) { return port_uart_poll(UART_H7, out); }

bool port_link_h7_send(const char *line, size_t len) {
    return port_uart_send(UART_H7, line, len);
}
