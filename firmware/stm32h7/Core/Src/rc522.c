/**
 * @file rc522.c
 * @brief Driver RC522 tren SPI1 — khoi tao, phat hien the, doc UID.
 *
 * Chi implement duong doc UID (REQA -> anticollision level 1). Duong nay du
 * cho MIFARE Classic 4-byte, Ultralight 7-byte va NTAG 7-byte UID.
 *
 * Moi truy cap thanh ghi la 2 byte SPI: byte dau la dia chi (bit7 = doc,
 * bit1..6 = address, bit0 = 0), byte sau la du lieu.
 */

#include "rc522.h"

#include <string.h>

#include "main.h"
#include "spi.h"

/* ---- Thanh ghi ---------------------------------------------------------- */
#define RC522_REG_COMMAND      0x01u
#define RC522_REG_COM_IRQ      0x04u
#define RC522_REG_ERROR        0x06u
#define RC522_REG_FIFO_DATA    0x09u
#define RC522_REG_FIFO_LEVEL   0x0Au
#define RC522_REG_BIT_FRAMING  0x0Du
#define RC522_REG_COLL         0x0Eu
#define RC522_REG_MODE         0x11u
#define RC522_REG_TX_CONTROL   0x14u
#define RC522_REG_TX_ASK       0x15u
#define RC522_REG_T_MODE       0x2Au
#define RC522_REG_T_PRESCALER  0x2Bu
#define RC522_REG_T_RELOAD_H   0x2Cu
#define RC522_REG_T_RELOAD_L   0x2Du
#define RC522_REG_VERSION      0x37u

/* ---- Lenh --------------------------------------------------------------- */
#define RC522_CMD_IDLE         0x00u
#define RC522_CMD_TRANSCEIVE   0x0Cu
#define RC522_CMD_SOFT_RESET   0x0Fu

/* ---- Bit cua ComIrqReg / ErrorReg --------------------------------------- */
#define RC522_IRQ_TIMER        0x01u
#define RC522_IRQ_IDLE         0x10u
#define RC522_IRQ_RX           0x20u
#define RC522_IRQ_SET1         0x80u

#define RC522_ERR_PROTOCOL     0x02u
#define RC522_ERR_PARITY       0x04u
#define RC522_ERR_BUFFER_OVF   0x20u

/* ---- PICC --------------------------------------------------------------- */
#define PICC_REQA              0x26u
#define PICC_SEL_CL1           0x93u
#define PICC_NVB               0x20u

#define RC522_MAX_FIFO         64u

static bool s_ready;

/* ---- Truy cap thanh ghi -------------------------------------------------- */

static void cs_low(void) {
    HAL_GPIO_WritePin(RFID_CS_GPIO_Port, RFID_CS_Pin, GPIO_PIN_RESET);
}

static void cs_high(void) {
    HAL_GPIO_WritePin(RFID_CS_GPIO_Port, RFID_CS_Pin, GPIO_PIN_SET);
}

static void write_reg(uint8_t addr, uint8_t value) {
    uint8_t buf[2];
    buf[0] = (uint8_t)((addr << 1) & 0x7Eu);
    buf[1] = value;
    cs_low();
    (void)HAL_SPI_Transmit(&hspi1, buf, 2, 10);
    cs_high();
}

static uint8_t read_reg(uint8_t addr) {
    uint8_t tx[2];
    uint8_t rx[2] = {0, 0};
    tx[0] = (uint8_t)(((addr << 1) & 0x7Eu) | 0x80u);
    tx[1] = 0x00u;
    cs_low();
    (void)HAL_SPI_TransmitReceive(&hspi1, tx, rx, 2, 10);
    cs_high();
    return rx[1];
}

static void set_bits(uint8_t addr, uint8_t mask) {
    write_reg(addr, (uint8_t)(read_reg(addr) | mask));
}

static void clear_bits(uint8_t addr, uint8_t mask) {
    write_reg(addr, (uint8_t)(read_reg(addr) & (uint8_t)~mask));
}

static void soft_reset(void) {
    write_reg(RC522_REG_COMMAND, RC522_CMD_SOFT_RESET);
    /* RC522 khong co chan READY nen phai cho sau reset mem. */
    for (volatile int i = 0; i < 2000; i++) {
        __NOP();
    }
}

/* ---- Duong truyen ------------------------------------------------------- */

/**
 * Gui du lieu qua FIFO va cho giao dich xong.
 *
 * @param send       Byte can gui.
 * @param send_len   So byte gui.
 * @param last_bits  So bit co nghia cua byte cuoi (0 = ca 8 bit).
 * @param out        Buffer nhan (co the NULL).
 * @param out_cap    Suc chua `out`.
 * @param out_len    So byte nhan duoc.
 */
static bool transceive(const uint8_t *send, uint8_t send_len, uint8_t last_bits,
                       uint8_t *out, size_t out_cap, size_t *out_len) {
    if (out_len != NULL) {
        *out_len = 0;
    }

    write_reg(RC522_REG_COMMAND, RC522_CMD_IDLE);
    write_reg(RC522_REG_COM_IRQ, (uint8_t)(RC522_IRQ_SET1 | RC522_IRQ_RX | RC522_IRQ_IDLE));
    write_reg(RC522_REG_FIFO_LEVEL, 0x80u); /* xoa FIFO */

    for (uint8_t i = 0; i < send_len; i++) {
        write_reg(RC522_REG_FIFO_DATA, send[i]);
    }

    write_reg(RC522_REG_BIT_FRAMING, last_bits);
    write_reg(RC522_REG_COMMAND, RC522_CMD_TRANSCEIVE);
    set_bits(RC522_REG_BIT_FRAMING, 0x80u); /* StartSend */

    /*
     * Cho toi khi co IRQ hoac het thoi gian. Vong dem thay cho timer vi
     * giao dich RFID ngan (~1-2 ms) va khong can do chinh xac.
     */
    uint8_t irq = 0;
    for (uint32_t spin = 0; spin < 200000u; spin++) {
        irq = read_reg(RC522_REG_COM_IRQ);
        if ((irq & (RC522_IRQ_RX | RC522_IRQ_IDLE)) || (irq & RC522_IRQ_TIMER)) {
            break;
        }
    }

    clear_bits(RC522_REG_BIT_FRAMING, 0x80u);

    uint8_t err = read_reg(RC522_REG_ERROR);
    /*
     * Doc CollReg de xoa co collision cua lan truoc. Anticollision co the
     * bao collision hop le, nen khong dung no de quyet dinh thanh cong.
     */
    (void)read_reg(RC522_REG_COLL);

    if ((err & (RC522_ERR_PROTOCOL | RC522_ERR_PARITY | RC522_ERR_BUFFER_OVF)) != 0u) {
        return false;
    }
    if ((irq & RC522_IRQ_RX) == 0u) {
        return false;
    }

    uint8_t n = read_reg(RC522_REG_FIFO_LEVEL);
    if (n > RC522_MAX_FIFO) {
        n = RC522_MAX_FIFO;
    }
    size_t copied = 0;
    for (uint8_t i = 0; i < n; i++) {
        uint8_t byte = read_reg(RC522_REG_FIFO_DATA);
        if (out != NULL && copied < out_cap) {
            out[copied++] = byte;
        }
    }
    if (out_len != NULL) {
        *out_len = copied;
    }
    return true;
}

/* ---- Khoi tao ----------------------------------------------------------- */

bool rc522_init(void) {
    s_ready = false;

    /* Reset cung qua chan RST (active low). */
    HAL_GPIO_WritePin(RFID_RST_GPIO_Port, RFID_RST_Pin, GPIO_PIN_RESET);
    for (volatile int i = 0; i < 2000; i++) {
        __NOP();
    }
    HAL_GPIO_WritePin(RFID_RST_GPIO_Port, RFID_RST_Pin, GPIO_PIN_SET);
    for (volatile int i = 0; i < 2000; i++) {
        __NOP();
    }

    soft_reset();

    /* Timer: TAuto=1, prescaler 0x3E -> ~ 25 ms cho moi lan truyen. */
    write_reg(RC522_REG_T_MODE, 0x8Du);
    write_reg(RC522_REG_T_PRESCALER, 0x3Eu);
    write_reg(RC522_REG_T_RELOAD_H, 0x00u);
    write_reg(RC522_REG_T_RELOAD_L, 0x1Eu);

    write_reg(RC522_REG_TX_ASK, 0x40u); /* 100% ASK */
    write_reg(RC522_REG_MODE, 0x3Du);   /* CRC preset 0x6363 */

    rc522_antenna(true);

    /*
     * Doc VersionReg: RC522 tra 0x91/0x92 (0x12 voi clone). Neu 0x00/0xFF thi
     * SPI chua thong. Khong bao loi cung de he thong van chay khi module chua
     * duoc han hoac day Dupont loi.
     */
    uint8_t version = read_reg(RC522_REG_VERSION);
    s_ready = (version != 0x00u && version != 0xFFu);
    return s_ready;
}

void rc522_antenna(bool on) {
    if (on) {
        set_bits(RC522_REG_TX_CONTROL, 0x03u);
    } else {
        clear_bits(RC522_REG_TX_CONTROL, 0x03u);
    }
}

bool rc522_card_present(void) {
    if (!s_ready) {
        return false;
    }
    uint8_t cmd = PICC_REQA;
    uint8_t atqa[2] = {0, 0};
    size_t got = 0;
    /* REQA la lenh 7 bit (0x26 >> 1 gui trong 7 bit). */
    return transceive(&cmd, 1, 0x07u, atqa, sizeof(atqa), &got) && got == 2;
}

int rc522_read_uid(char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return 0;
    }
    out[0] = '\0';
    if (!s_ready) {
        return 0;
    }

    uint8_t reqa = PICC_REQA;
    uint8_t atqa[2] = {0, 0};
    size_t got = 0;
    if (!transceive(&reqa, 1, 0x07u, atqa, sizeof(atqa), &got) || got != 2) {
        return 0;
    }

    uint8_t sel[2] = {PICC_SEL_CL1, PICC_NVB};
    uint8_t response[5] = {0, 0, 0, 0, 0};
    if (!transceive(sel, 2, 0x00u, response, sizeof(response), &got) || got != 5) {
        return 0;
    }

    uint8_t bcc = (uint8_t)(response[0] ^ response[1] ^ response[2] ^ response[3]);
    if (bcc != response[4]) {
        return 0;
    }

    int n = 4;
    if (n > RC522_UID_MAX) {
        n = RC522_UID_MAX;
    }

    static const char hex[] = "0123456789abcdef";
    size_t pos = 0;
    for (int i = 0; i < n; i++) {
        if (pos + 2 >= out_len) {
            break;
        }
        out[pos++] = hex[(response[i] >> 4) & 0x0Fu];
        out[pos++] = hex[response[i] & 0x0Fu];
    }
    out[pos] = '\0';
    return (int)(pos / 2);
}
