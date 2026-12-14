/**
 * @file uart_link.c
 * @brief Lien lac NDJSON voi ESP32-S3 tren USART1 — ring buffer 2 chieu.
 *
 * Thiet ke:
 *   - RX: ngat tung byte, ghi vao ring buffer, tach dong khi gap '\n' hoac
 *     '\r'. Dong qua dai (>= UART_NDJSON_MAX_LINE) bi bo va tang dem loi.
 *   - TX: khong gui trong ngat. Hang doi giu con tro toi buffer cua caller,
 *     va `uart_link_tx_pump` goi HAL_UART_Transmit trong ngu canh chinh.
 *
 * Tai sao TX khong dung ngat: HAL_UART_Transmit_IT can buffer song song voi
 * toc do UART (115200 ~ 11.5 KB/s). Frame slot 10 o chi ~120 byte nen gui
 * blocking 10 ms la chap nhan duoc, nhung goi blocking trong vong lap chinh
 * se lam treo man hinh. Hang doi + pump cho phep chu dong chia nho.
 */

#include "uart_link.h"

#include <string.h>

#include "main.h"
#include "usart.h"

/* ---- Hang doi TX -------------------------------------------------------- */

/*
 * Moi phan tu hang doi chi giu con tro + do dai, KHONG copy noi dung.
 * Doi lai: buffer cua caller phai con song khi pump. Cac frame trong app.c
 * duoc sinh ra tren buffer tinh (static) nen thoa man.
 */
#define TX_QUEUE_DEPTH 8

typedef struct {
    const char *data;
    size_t len;
} tx_item_t;

static tx_item_t s_txq[TX_QUEUE_DEPTH];
static volatile uint8_t s_tx_head;
static volatile uint8_t s_tx_tail;
static volatile uint32_t s_tx_drop;

/* ---- Hang doi RX -------------------------------------------------------- */

#define RX_LINE_QUEUE_DEPTH 8

static ndjson_frame_t s_rxq[RX_LINE_QUEUE_DEPTH];
static volatile uint8_t s_rx_head;
static volatile uint8_t s_rx_tail;
static volatile uint32_t s_rx_errors;

/* Byte dang nhan. Ham callback cua HAL chi cho 1 byte. */
static uint8_t s_rx_byte;

/* Bo dem tich luy dong hien tai. */
static char s_line[UART_NDJSON_MAX_LINE];
static uint16_t s_line_len;
static bool s_line_overflow;

void uart_link_init(void) {
    s_tx_head = 0;
    s_tx_tail = 0;
    s_tx_drop = 0;
    s_rx_head = 0;
    s_rx_tail = 0;
    s_rx_errors = 0;
    s_line_len = 0;
    s_line_overflow = false;

    (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1);
}

/* ---- Nhan --------------------------------------------------------------- */

static void push_frame(const ndjson_frame_t *frame) {
    uint8_t next = (uint8_t)((s_rx_head + 1u) % RX_LINE_QUEUE_DEPTH);
    if (next == s_rx_tail) {
        /* Hang doi day: ghi de frame cu nhat de khong bao gio block. */
        s_rx_tail = (uint8_t)((s_rx_tail + 1u) % RX_LINE_QUEUE_DEPTH);
        s_rx_errors++;
    }
    s_rxq[s_rx_head] = *frame;
    s_rx_head = next;
}

static void finish_line(void) {
    if (s_line_overflow) {
        s_line_overflow = false;
        s_line_len = 0;
        s_rx_errors++;
        return;
    }
    if (s_line_len == 0) {
        return;
    }
    s_line[s_line_len] = '\0';

    ndjson_frame_t frame;
    if (ndjson_parse_line(s_line, &frame) && frame.type != NDJSON_UNKNOWN) {
        push_frame(&frame);
    } else {
        s_rx_errors++;
    }
    s_line_len = 0;
}

static void feed_byte(uint8_t byte) {
    if (byte == (uint8_t)'\n' || byte == (uint8_t)'\r') {
        finish_line();
        return;
    }
    if (s_line_overflow || s_line_len >= (uint16_t)(UART_NDJSON_MAX_LINE - 1u)) {
        /* Dong qua dai: bo toi khi gap '\n' de resync. */
        s_line_overflow = true;
        return;
    }
    s_line[s_line_len++] = (char)byte;
}

void HAL_UART_RxCpltCallback(UART_HandleTypeDef *huart) {
    if (huart->Instance != USART1) {
        return;
    }
    feed_byte(s_rx_byte);
    (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1);
}

void HAL_UART_ErrorCallback(UART_HandleTypeDef *huart) {
    if (huart->Instance != USART1) {
        return;
    }
    /*
     * Overrun / noise: xoa dong dang do va nhan lai, neu khong UART se dung
     * im lang mai.
     */
    s_line_len = 0;
    s_line_overflow = false;
    s_rx_errors++;
    __HAL_UART_CLEAR_OREFLAG(huart);
    (void)HAL_UART_Receive_IT(&huart1, &s_rx_byte, 1);
}

bool uart_link_poll(ndjson_frame_t *out) {
    if (out == NULL || s_rx_tail == s_rx_head) {
        return false;
    }
    *out = s_rxq[s_rx_tail];
    s_rx_tail = (uint8_t)((s_rx_tail + 1u) % RX_LINE_QUEUE_DEPTH);
    return true;
}

/* ---- Gui ---------------------------------------------------------------- */

bool uart_link_send(const char *line, size_t len) {
    if (line == NULL || len == 0u) {
        return false;
    }
    uint8_t next = (uint8_t)((s_tx_head + 1u) % TX_QUEUE_DEPTH);
    if (next == s_tx_tail) {
        s_tx_drop++;
        return false;
    }
    s_txq[s_tx_head].data = line;
    s_txq[s_tx_head].len = len;
    s_tx_head = next;
    return true;
}

void uart_link_tx_pump(void) {
    /*
     * Gui toi da 2 frame moi lan de khong giu vong lap chinh qua lau:
     * 1 frame ~ 120 byte o 115200 ~ 10 ms. Vong lap chinh chay 10 ms, nen
     * gui 1 frame/lan la du cho nhip hien tai.
     *
     * KET THUC BANG '\n': `ndjson_build_*` tra ve do dai chuoi JSON ma KHONG
     * co ky tu xuong dong, trong khi dau doc ben kia (ESP32-S3 `rx_task`,
     * `uart_link.c` cua H7) tach frame theo '\n'/'\\r'. Ban truoc gui thieu
     * '\n' nen S3 nhan du byte (rx_bytes > 0) ma khong bao gio parse duoc
     * frame nao — H7 vinh vien `online: false` du day thong va firmware dung.
     * Do that: 49 byte toi trong 10 s, khong co frame nao.
     */
    static const char s_newline = '\n';

    for (int i = 0; i < 2; i++) {
        if (s_tx_tail == s_tx_head) {
            return;
        }
        tx_item_t item = s_txq[s_tx_tail];
        s_tx_tail = (uint8_t)((s_tx_tail + 1u) % TX_QUEUE_DEPTH);

        (void)HAL_UART_Transmit(&huart1, (uint8_t *)item.data, (uint16_t)item.len, 50);
        if (item.len == 0u || item.data[item.len - 1u] != '\n') {
            (void)HAL_UART_Transmit(&huart1, (uint8_t *)&s_newline, 1u, 10);
        }
    }
}

uint32_t uart_link_drop_count(void) { return s_tx_drop; }

uint32_t uart_link_rx_error_count(void) { return s_rx_errors; }
