/**
 * @file port_uart.h
 * @brief UART dong goi theo chieu NDJSON: RX theo ngat, TX theo hang doi.
 *
 * Dung chung cho ca 3 duong (UART0 <-> H7, UART1 <-> CAM, UART2 <-> P4).
 * Chi van chuyen byte; parse/serialize nam trong `uart_ndjson.c`.
 */
#ifndef PORT_UART_H
#define PORT_UART_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "driver/uart.h"
#include "uart_ndjson.h"

#ifdef __cplusplus
extern "C" {
#endif

#define PORT_UART_RX_BUF 1024
#define PORT_UART_TX_BUF 512
/** So frame da parse giu trong hang doi. */
#define PORT_UART_LINE_QUEUE 8

/** Mo ta mot duong UART. */
typedef struct {
    uart_port_t port;
    gpio_num_t tx_pin;
    gpio_num_t rx_pin;
    const char *name; /**< "h7" / "cam" / "p4" — hien trong log */
} port_uart_config_t;

/** Cau hinh UART + bat task doc. Tra false neu loi. */
bool port_uart_start(const port_uart_config_t *cfg);

/** Lay 1 frame da parse, khong block. */
bool port_uart_poll(uart_port_t port, ndjson_frame_t *out);

/**
 * So byte da nhan tren cong do tu luc khoi tao.
 *
 * Dung de phan biet "day khong thong" voi "frame khong parse duoc": > 0 nghia
 * la co tin hieu vat ly, = 0 nghia la chua co byte nao toi chan RX.
 */
unsigned port_uart_rx_bytes(uart_port_t port);

/**
 * Gui 1 dong NDJSON. Ham tu them '\n' neu chua co.
 * Dung lock noi bo nen goi duoc tu nhieu task.
 */
bool port_uart_send(uart_port_t port, const char *line, size_t len);

/** Gui frame `cmd` cho H7 (ham tien ich, build + gui). */
bool port_uart_send_cmd(uart_port_t port, const char *servo, const char *tft_msg,
                        const char *tft_color, bool has_hold_ms, long hold_ms,
                        const char *cmd_id);

#ifdef __cplusplus
}
#endif

#endif /* PORT_UART_H */
