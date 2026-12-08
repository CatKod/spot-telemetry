/**
 * @file uart_link.h
 * @brief Lien lac NDJSON voi ESP32-S3 tren USART1 (PA9 TX / PA10 RX, 115200).
 *
 * Nhiem vu:
 *   - Nhan byte bang ngat, gom thanh dong '\n', dua qua `uart_ndjson_parse_line`.
 *   - Gui frame bang cach dat con tro + do dai vao hang doi, phuc vu trong
 *     ngu canh chinh (khong gui trong ngat de tranh tranh chap).
 *
 * Khong chua logic nghiep vu: chi van chuyen byte. Parse/serialize nam trong
 * `uart_ndjson.c` (portable, da co 86 test tren host).
 */
#ifndef UART_LINK_H
#define UART_LINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "uart_ndjson.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Bat ngat nhan. Goi sau `MX_USART1_UART_Init`. */
void uart_link_init(void);

/**
 * Lay frame da parse (khong block).
 * @return true neu co frame moi trong `out`.
 */
bool uart_link_poll(ndjson_frame_t *out);

/**
 * Gui 1 dong NDJSON (da co '\n' o cuoi hoac chua — ham tu them).
 * Khong block: dua vao hang doi, `uart_link_tx_pump` gui dan.
 * @return false neu hang doi day (S3 khong doc kip).
 */
bool uart_link_send(const char *line, size_t len);

/** Goi dinh ky tu vong lap chinh de day byte trong hang doi ra UART. */
void uart_link_tx_pump(void);

/** So dong bi mat vi hang doi day — chan doan khi day cap loi. */
uint32_t uart_link_drop_count(void);

/** So lan loi frame (khong parse duoc / qua dai). */
uint32_t uart_link_rx_error_count(void);

#ifdef __cplusplus
}
#endif

#endif /* UART_LINK_H */
