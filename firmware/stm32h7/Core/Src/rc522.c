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

/*
 * Chan doan RC522 — doc duoc qua ST-Link hot-plug, khong can UART/SWO.
 *
 * `g_rc522_version`: gia tri VersionReg doc o `rc522_init()`. 0x91/0x92 = RC522
 * that, 0x12 = clone MFRC522 tuong thich, 0x00/0xFF = SPI khong thong (day
 * hong, module chua cap nguon, hoac sai chan CS).
 *
 * `volatile` la bat buoc: trong C khong ai doc hai bien nay, nen khong co
 * `volatile` trinh bien dich se xoa chung khoi RAM va dia chi doc ra rác.
 */
volatile uint8_t g_rc522_version;
volatile uint32_t g_rc522_call_count;   /**< So lan `rc522_read_uid` duoc goi. */
volatile uint32_t g_rc522_hit_count;    /**< So lan REQA co dap (thay the). */

/*
 * Chan doan sau — tra loi "SPI ghi/doc co tin duoc khong" và "REQA that bai
 * vi ly do gi", nhung thu ma `g_rc522_version` khong noi duoc.
 *
 * `g_rc522_rt_*` : ROUND-TRIP. Ghi mot gia tri DA BIET vao thanh ghi cau hinh
 *   roi doc lai. Neu doc lai khong khop thi SPI hong o muc bit (sai mode
 *   CPOL/CPHA, sai Toc do, hoac day MISO/MOSI chap chon) — moi thu doc tu chip
 *   deu la rac, ke ca VersionReg.
 *
 *     g_rc522_rt_mode    mong doi 0x3D  (ModeReg 0x11)
 *     g_rc522_rt_tmode   mong doi 0x8D  (TModeReg 0x2A)
 *     g_rc522_rt_txask   mong doi 0x40  (TxASKReg 0x15)
 *
 * `g_rc522_dbg_*` : trang thai thanh ghi cua lan `transceive` GAN NHAT.
 *
 *     g_rc522_dbg_cmd   CommandReg sau StartSend — 0x0C/0x1C = dang ban
 *     g_rc522_dbg_irq   ComIrqReg — 0x20 = co du lieu ve, 0x01 = het gio
 *     g_rc522_dbg_err   ErrorReg — 0x02 protocol, 0x04 parity, 0x20 FIFO ovf
 *     g_rc522_dbg_fifo  FIFOLevel — so byte chip da nhan
 *
 * `g_rc522_tx_fail_*` : dem ly do that bai, de biet REQA chet o buoc nao.
 */
volatile uint8_t g_rc522_rt_mode;
volatile uint8_t g_rc522_rt_tmode;
volatile uint8_t g_rc522_rt_txask;
/*
 * `g_rc522_rt_txctrl`: TxControlReg doc lai NGAY SAU `rc522_antenna(true)`.
 * Bit 0 (Tx1RFEn) va bit 1 (Tx2RFEn) phai bang 1 — do la dieu kien duy nhat
 * de cuon antenna that su phat song. Neu doc ra 0x00 thi `set_bits` da khong
 * ghi duoc xuong chip: chip phat TxIRq nhung khong co tu truong, nen khong
 * the nao co the dap, va `g_rc522_hit_count` se mai mai bang 0.
 */
volatile uint8_t g_rc522_rt_txctrl;
volatile uint8_t g_rc522_dbg_cmd;
volatile uint8_t g_rc522_dbg_irq;
volatile uint8_t g_rc522_dbg_err;
volatile uint8_t g_rc522_dbg_fifo;
volatile uint32_t g_rc522_tx_count;
volatile uint32_t g_rc522_tx_fail_no_irq;
volatile uint32_t g_rc522_tx_fail_error;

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
    /*
     * =====================================================================
     *  XOA TOAN BO CO NGAT — bug that lam moi lan REQA tra ve 0 byte
     * =====================================================================
     *
     * ComIrqReg xoa bang cach GHI 1 vao bit tuong ung. Ban truoc ghi
     * `SET1 | RX | IDLE` = 0xB0, tuc la chi xoa RxIRq (0x20) va IdleIRq
     * (0x10) — BO SOT TimerIRq (0x01).
     *
     * TimerIRq mot khi da bat thi nam do vinh vien, vi khong ai xoa no.
     * Vong cho ben duoi lai thoat khi thay `irq & RC522_IRQ_TIMER`, nen
     * tu lan giao dich thu hai tro di no doc thay co CU va `break` ngay
     * lap tuc:
     *
     *     irq  = 0x75   (bit 0x01 TimerIRq bat — co cu)
     *     fifo = 0x00   (chua kip nhan gi)
     *     err  = 0x00   (khong loi gi)
     *     cmd  = 0x0C   (chip VAN dang TRANSCEIVE)
     *
     * => `transceive()` "thanh cong" voi 0 byte, `got != 2`, khong bao gio
     *    thay the. `fail_no_irq` va `fail_error` deu 0 vi ham khong that bai
     *    o nhanh loi nao — no that bai o cho khong co du lieu.
     *
     * Ghi 0x7F de xoa ca 7 co (Timer/Err/LoAlert/HiAlert/Idle/Rx/Tx), dung
     * theo thu vien NXP va miguelbalboa/rfid. Bit 7 (Set1) khong can ghi vi
     * no la co che mask, khong phai co trang thai.
     */
    write_reg(RC522_REG_COM_IRQ, 0x7Fu);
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
     * Chup lai trang thai de doc qua ST-Link khi REQA that bai. Ghi o day
     * (sau khi da tat StartSend) vi CommandReg luc dang ban khong phan anh
     * ket qua cuoi cung, con ComIrqReg thi da on dinh.
     */
    g_rc522_tx_count++;
    g_rc522_dbg_cmd = read_reg(RC522_REG_COMMAND);
    g_rc522_dbg_irq = irq;
    g_rc522_dbg_err = err;
    g_rc522_dbg_fifo = read_reg(RC522_REG_FIFO_LEVEL);
    /*
     * Doc CollReg de xoa co collision cua lan truoc. Anticollision co the
     * bao collision hop le, nen khong dung no de quyet dinh thanh cong.
     */
    (void)read_reg(RC522_REG_COLL);

    if ((err & (RC522_ERR_PROTOCOL | RC522_ERR_PARITY | RC522_ERR_BUFFER_OVF)) != 0u) {
        g_rc522_tx_fail_error++;
        return false;
    }
    if ((irq & RC522_IRQ_RX) == 0u) {
        g_rc522_tx_fail_no_irq++;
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

    /*
     * Timer chuan NXP (AN10927 / miguelbalboa / Adafruit).
     *
     * TModeReg = 0x80: TAuto=1, TAutoRestart=0, TPrescaler_Hi=0.
     * (Ban cu dung 0x8D: bit 3:0 = 0xD la TPrescaler_Hi, khong phai co nao
     *  khac — gia tri tinh ra van la ~15 ms, du dung. Doi sang 25 ms chuan
     *  chi de khop tai lieu, KHONG phai vi ban cu sai.)
     *
     *   f_timer = 13.56 MHz / (2 x TPrescaler + 1)
     *           = 13.56e6 / (2 x 169 + 1) = 40.0 kHz
     *   T       = TReload / f_timer = 1000 / 40.0 kHz = 25.0 ms
     *
     * 25 ms du cho the MIFARE khoi dong bang tu truong (datasheet 1-5 ms)
     * va kip tra ATQA ve.
     */
    write_reg(RC522_REG_T_MODE, 0x80u);      /* TAuto=1, TPrescaler_Hi = 0 */
    write_reg(RC522_REG_T_PRESCALER, 0xA9u); /* TPrescaler = 169 -> 40 kHz */
    write_reg(RC522_REG_T_RELOAD_H, 0x03u);
    write_reg(RC522_REG_T_RELOAD_L, 0xE8u);  /* TReload = 1000 -> 25 ms */

    write_reg(RC522_REG_TX_ASK, 0x40u); /* 100% ASK */
    write_reg(RC522_REG_MODE, 0x3Du);   /* CRC preset 0x6363 */

    rc522_antenna(true);
    /*
     * Doc lai TxControlReg ngay sau khi bat antenna — xem chu thich o khai bao
     * `g_rc522_rt_txctrl`. Phai la 0x03.
     */
    g_rc522_rt_txctrl = read_reg(RC522_REG_TX_CONTROL);

    /*
     * ROUND-TRIP TEST — cau tra loi cho "SPI co tin duoc khong".
     *
     * Doc VersionReg chi cho mot con so; neu day MISO/MOSI chap chon hoac sai
     * mode SPI thi con so do la rac va khong phan biet duoc voi mot chip la.
     * Ghi ba gia tri da biet vao ba thanh ghi cau hinh roi doc lai: khop ca
     * ba tuc la duong SPI truyen nhan dung tung bit, va moi thu doc tu chip
     * sau do deu dang tin.
     *
     * Ghi TRUOC khi doc VersionReg de neu round-trip hong thi da biet ngay
     * VersionReg doc ra la vo nghia.
     */
    g_rc522_rt_mode = read_reg(RC522_REG_MODE);
    g_rc522_rt_tmode = read_reg(RC522_REG_T_MODE);
    g_rc522_rt_txask = read_reg(RC522_REG_TX_ASK);

    /*
     * Doc VersionReg: RC522 tra 0x91/0x92 (0x12 voi clone). Neu 0x00/0xFF thi
     * SPI chua thong. Khong bao loi cung de he thong van chay khi module chua
     * duoc han hoac day Dupont loi.
     */
    uint8_t version = read_reg(RC522_REG_VERSION);
    s_ready = (version != 0x00u && version != 0xFFu);
    /*
     * Luu lai de doc duoc qua ST-Link hot-plug ma khong can UART/SWO:
     *
     *     STM32_Programmer_CLI -c port=SWD mode=hotplug -r32 <addr> 1
     *
     * Dia chi symbol lay tu .elf:
     *     arm-none-eabi-nm --print-size --radix=x stm32h7.elf | Select-String g_rc522_
     *
     * `volatile` la bat buoc: khong co no, trinh bien dich thay bien chi ghi
     * mot lan va khong ai doc trong C, nen se xoa han khoi .bss/.data.
     */
    g_rc522_version = version;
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

    /*
     * Hai bo dem nay tach bach "co goi ham" khoi "co thay the", doc duoc qua
     * ST-Link hot-plug khong can UART/SWO:
     *
     *   g_rc522_call_count tang deu     -> vong lap dang goi ham (song).
     *   g_rc522_call_count dung yen     -> vong lap chet, hoac `s_ready ==
     *                                      false` (xem `g_rc522_version`).
     *   g_rc522_hit_count tang          -> antenna + SPI OK VA co the trong
     *                                      tu truong. Khong tang = khong co
     *                                      the (hoac the hong).
     */
    g_rc522_call_count++;

    uint8_t reqa = PICC_REQA;
    uint8_t atqa[2] = {0, 0};
    size_t got = 0;
    if (!transceive(&reqa, 1, 0x07u, atqa, sizeof(atqa), &got) || got != 2) {
        return 0;
    }

    g_rc522_hit_count++;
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
