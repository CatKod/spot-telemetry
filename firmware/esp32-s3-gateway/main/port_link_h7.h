/**
 * @file port_link_h7.h
 * @brief UART0 <-> STM32H7 (GPIO4 TX / GPIO5 RX, 115200).
 */
#ifndef PORT_LINK_H7_H
#define PORT_LINK_H7_H

#include <stdbool.h>

#include "uart_ndjson.h"

#ifdef __cplusplus
extern "C" {
#endif

bool port_link_h7_init(void);

/** Lay frame H7 gui len, khong block. */
bool port_link_h7_poll(ndjson_frame_t *out);

/** Gui 1 dong NDJSON xuong H7. */
bool port_link_h7_send(const char *line, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* PORT_LINK_H7_H */
