/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file port_link_s3.h
 * @brief Duong UART (GPIO32 TX / GPIO33 RX) <-> ESP32-S3: nhan `ctx`, hoi
 *        `tool_req` va cho `tool_res`. Lop IDF; dinh dang frame o `p4_ctx_link.h`.
 *
 * Contract: `contracts/uart-protocol/s3-p4.schema.json`.
 * Pinout:   `docs/pinout-diagram.md` muc 2.4 — P4 `GPIO32` (TX) -> S3 `GPIO9`
 *           (RX), P4 `GPIO33` (RX) <- S3 `GPIO8` (TX), noi cheo TX/RX.
 *
 * Vi sao UART1 chu khong phai UART0: `CONFIG_ESP_CONSOLE_UART_NUM=0` (console
 * va nap firmware qua UART0/USB-JTAG), nen UART1 va UART2 deu trong. Ten goi
 * "UART2" trong SPEC la UART2 *cua ESP32-S3*; dau day ben P4 la UART1. Giu
 * nguyen GPIO32/33 theo pinout, chi khac so hieu peripheral.
 */
#ifndef PORT_LINK_S3_H
#define PORT_LINK_S3_H

#include <stdbool.h>
#include <stddef.h>

#include "p4_ctx_link.h"

#ifdef __cplusplus
extern "C" {
#endif

/** UART phia P4. UART0 la console; UART1/2 trong. */
#define P4_LINK_UART_NUM   1
#define P4_LINK_TX_GPIO    32
#define P4_LINK_RX_GPIO    33
#define P4_LINK_BAUD       115200

/**
 * Khoi dong UART + task nhan. Goi SAU khi log/console da san sang, TRUOC khi
 * mo model: task nhan chi ton ~4 KB stack va khong cham PSRAM.
 */
bool port_link_s3_init(void);

/** Ban sao trang thai bai moi nhat (thread-safe). `out` duoc ghi ca khi chua
 *  co `ctx` nao — khi do `out->valid == false`. */
void port_link_s3_ctx(p4_ctx_t *out);

/** True neu da nhan `ctx` it nhat mot lan. */
bool port_link_s3_have_ctx(void);

/**
 * Gui `tool_req` va cho `tool_res` khop `req_id`.
 *
 * `out_data_free` / `reason` duoc ghi neu S3 tra ve. Tra ve false khi timeout
 * hoac S3 bao `ok:false` — ben goi phai noi that voi nguoi dung, khong bia so.
 *
 * @param tool          GET_SLOTS | CHECK_CARD | GET_SESSION
 * @param arg           doi so, NULL neu khong co
 * @param timeout_ms    cho toi da; nen <= 1500 vi day la duong chat
 * @param out_data_free ghi `data.free` neu co; co the NULL
 * @param reason        ghi `data.reason` khi that bai; co the NULL
 */
bool port_link_s3_tool_call(const char *tool, const char *arg, int timeout_ms,
                            int *out_data_free, char *reason, size_t reason_cap);

/** True neu S3 gui frame bat ky trong 30 s gan nhat. */
bool port_link_s3_online(void);

/** So frame da parse duoc (chan doan). */
unsigned port_link_s3_rx_frames(void);
/** So byte da nhan (chan doan). */
unsigned port_link_s3_rx_bytes(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_LINK_S3_H */
