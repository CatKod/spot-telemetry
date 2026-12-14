/**
 * @file tft_st7796.c
 * @brief Driver ST7796U tren SPI2 + font bitmap 5x7 viet tay.
 *
 * SPI2 da duoc cau hinh ho tro SPI mode 0 (CPOL=0, CPHA=1EDGE) va DataSize
 * 8 bit sau khi sua `.ioc`. ST7796 chi ho tro SPI mode 0 nen khong can doi.
 *
 * Khong dung DMA: cac man hinh ve it va tung o duoc ve rieng, xem chu thich
 * trong tft_st7796.h.
 */

#include "tft_st7796.h"

#include <string.h>

#include "main.h"
#include "spi.h"

/* ---- Lenh ST7796 -------------------------------------------------------- */
#define ST_SWRESET 0x01u
#define ST_SLPOUT  0x11u
#define ST_DISPON  0x29u
#define ST_CASET   0x2Au
#define ST_RASET   0x2Bu
#define ST_RAMWR   0x2Cu
#define ST_MADCTL  0x36u
#define ST_COLMOD  0x3Au
#define ST_INVON   0x21u

/* MADCTL: MY=0 MX=0 MV=1 -> xoay doc 320x480, RGB. */
#define ST_MADCTL_VALUE 0x48u
/* COLMOD: 0x55 = 16 bit/pixel (RGB565). */
#define ST_COLMOD_VALUE 0x55u

/* ---- Chan dieu khien ---------------------------------------------------- */

static void cs_low(void) { HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_RESET); }
static void cs_high(void) { HAL_GPIO_WritePin(LCD_CS_GPIO_Port, LCD_CS_Pin, GPIO_PIN_SET); }
static void dc_cmd(void) { HAL_GPIO_WritePin(LCD_RS_GPIO_Port, LCD_RS_Pin, GPIO_PIN_RESET); }
static void dc_data(void) { HAL_GPIO_WritePin(LCD_RS_GPIO_Port, LCD_RS_Pin, GPIO_PIN_SET); }

static void write_cmd(uint8_t cmd) {
    dc_cmd();
    cs_low();
    (void)HAL_SPI_Transmit(&hspi2, &cmd, 1, 50);
    cs_high();
}

/*
 * Vien lenh + tham so: CS giu THAP suot ca cum.
 *
 * ST7796 (va phan lon panel SPI) yeu cau CS giu low tu byte lenh toi het byte
 * tham so cua lenh do. Ban truoc ha CS sau MOI lan truyen, nen lenh va tham so
 * cua no bi tach thanh 2 transaction — panel hieu do la 2 lenh roi rac va bo
 * qua tham so. Trieu chung: init "chay" khong loi (SPI van gui du byte, HAL
 * tra HAL_OK) nhung man hinh khong bao gio sang hinh dung.
 */
static void write_cmd_args(uint8_t cmd, const uint8_t *args, uint16_t len) {
    dc_cmd();
    cs_low();
    (void)HAL_SPI_Transmit(&hspi2, &cmd, 1, 50);
    if (len > 0u) {
        dc_data();
        (void)HAL_SPI_Transmit(&hspi2, (uint8_t *)args, len, 500);
    }
    cs_high();
}

static void write_reg8(uint8_t cmd, uint8_t value) { write_cmd_args(cmd, &value, 1); }

/*
 * Mo cua so ghi va giu CS THAP khi tra ve.
 *
 * Day la cung mot loi voi `write_cmd_args`: ban cu gui CASET bang write_cmd()
 * (CS thap -> cao) roi gui tham so bang mot ham write_data() rieng (CS thap ->
 * cao lan nua). Neu panel yeu cau CS giu lien suot cum lenh, no khong bao gio
 * nhan duoc 4 byte toa do -> cua so luon la (0,0,0,0) -> toan bo RAM hien thi
 * giu nguyen trang thai khoi tao (trang xam deu), du init sequence dung.
 *
 * Ham nay de CS thap khi tra ve; nguoi goi phai gui pixel roi cs_high().
 */
static void set_window_open(int x, int y, int w, int h) {
    int x1 = x;
    int y1 = y;
    int x2 = x + w - 1;
    int y2 = y + h - 1;

    uint8_t caset[4] = {(uint8_t)(x1 >> 8), (uint8_t)(x1 & 0xFF), (uint8_t)(x2 >> 8),
                        (uint8_t)(x2 & 0xFF)};
    uint8_t raset[4] = {(uint8_t)(y1 >> 8), (uint8_t)(y1 & 0xFF), (uint8_t)(y2 >> 8),
                        (uint8_t)(y2 & 0xFF)};

    cs_low();

    uint8_t cmd = ST_CASET;
    dc_cmd();
    (void)HAL_SPI_Transmit(&hspi2, &cmd, 1u, 50u);
    dc_data();
    (void)HAL_SPI_Transmit(&hspi2, caset, sizeof(caset), 500u);

    cmd = ST_RASET;
    dc_cmd();
    (void)HAL_SPI_Transmit(&hspi2, &cmd, 1u, 50u);
    dc_data();
    (void)HAL_SPI_Transmit(&hspi2, raset, sizeof(raset), 500u);

    cmd = ST_RAMWR;
    dc_cmd();
    (void)HAL_SPI_Transmit(&hspi2, &cmd, 1u, 50u);
    dc_data();
    /* CS van THAP — pixel gui tiep ngay sau day trong cung transaction. */
}

/* ---- Font 5x7 ----------------------------------------------------------- */

/*
 * Moi ky tu: 5 cot, moi cot 7 bit (bit0 = hang tren cung).
 * Chi phu cac ky tu ASCII 0x20..0x7F. Ky tu ngoai mien ve dau '?'.
 */
static const uint8_t font5x7[96][5] = {
    /* 0x20 ' ' */ {0x00, 0x00, 0x00, 0x00, 0x00},
    /* 0x21 '!' */ {0x00, 0x00, 0x5F, 0x00, 0x00},
    /* 0x22 '"' */ {0x00, 0x07, 0x00, 0x07, 0x00},
    /* 0x23 '#' */ {0x14, 0x7F, 0x14, 0x7F, 0x14},
    /* 0x24 '$' */ {0x24, 0x2A, 0x7F, 0x2A, 0x12},
    /* 0x25 '%' */ {0x23, 0x13, 0x08, 0x64, 0x62},
    /* 0x26 '&' */ {0x36, 0x49, 0x55, 0x22, 0x50},
    /* 0x27 quote */ {0x00, 0x05, 0x03, 0x00, 0x00},
    /* 0x28 '(' */ {0x00, 0x1C, 0x22, 0x41, 0x00},
    /* 0x29 ')' */ {0x00, 0x41, 0x22, 0x1C, 0x00},
    /* 0x2A '*' */ {0x08, 0x2A, 0x1C, 0x2A, 0x08},
    /* 0x2B '+' */ {0x08, 0x08, 0x3E, 0x08, 0x08},
    /* 0x2C ',' */ {0x00, 0x50, 0x30, 0x00, 0x00},
    /* 0x2D '-' */ {0x08, 0x08, 0x08, 0x08, 0x08},
    /* 0x2E '.' */ {0x00, 0x60, 0x60, 0x00, 0x00},
    /* 0x2F '/' */ {0x20, 0x10, 0x08, 0x04, 0x02},
    /* 0x30 '0' */ {0x3E, 0x51, 0x49, 0x45, 0x3E},
    /* 0x31 '1' */ {0x00, 0x42, 0x7F, 0x40, 0x00},
    /* 0x32 '2' */ {0x42, 0x61, 0x51, 0x49, 0x46},
    /* 0x33 '3' */ {0x21, 0x41, 0x45, 0x4B, 0x31},
    /* 0x34 '4' */ {0x18, 0x14, 0x12, 0x7F, 0x10},
    /* 0x35 '5' */ {0x27, 0x45, 0x45, 0x45, 0x39},
    /* 0x36 '6' */ {0x3C, 0x4A, 0x49, 0x49, 0x30},
    /* 0x37 '7' */ {0x01, 0x71, 0x09, 0x05, 0x03},
    /* 0x38 '8' */ {0x36, 0x49, 0x49, 0x49, 0x36},
    /* 0x39 '9' */ {0x06, 0x49, 0x49, 0x29, 0x1E},
    /* 0x3A ':' */ {0x00, 0x36, 0x36, 0x00, 0x00},
    /* 0x3B ';' */ {0x00, 0x56, 0x36, 0x00, 0x00},
    /* 0x3C '<' */ {0x08, 0x14, 0x22, 0x41, 0x00},
    /* 0x3D '=' */ {0x14, 0x14, 0x14, 0x14, 0x14},
    /* 0x3E '>' */ {0x00, 0x41, 0x22, 0x14, 0x08},
    /* 0x3F '?' */ {0x02, 0x01, 0x51, 0x09, 0x06},
    /* 0x40 '@' */ {0x32, 0x49, 0x79, 0x41, 0x3E},
    /* 0x41 'A' */ {0x7E, 0x11, 0x11, 0x11, 0x7E},
    /* 0x42 'B' */ {0x7F, 0x49, 0x49, 0x49, 0x36},
    /* 0x43 'C' */ {0x3E, 0x41, 0x41, 0x41, 0x22},
    /* 0x44 'D' */ {0x7F, 0x41, 0x41, 0x22, 0x1C},
    /* 0x45 'E' */ {0x7F, 0x49, 0x49, 0x49, 0x41},
    /* 0x46 'F' */ {0x7F, 0x09, 0x09, 0x09, 0x01},
    /* 0x47 'G' */ {0x3E, 0x41, 0x49, 0x49, 0x7A},
    /* 0x48 'H' */ {0x7F, 0x08, 0x08, 0x08, 0x7F},
    /* 0x49 'I' */ {0x00, 0x41, 0x7F, 0x41, 0x00},
    /* 0x4A 'J' */ {0x20, 0x40, 0x41, 0x3F, 0x01},
    /* 0x4B 'K' */ {0x7F, 0x08, 0x14, 0x22, 0x41},
    /* 0x4C 'L' */ {0x7F, 0x40, 0x40, 0x40, 0x40},
    /* 0x4D 'M' */ {0x7F, 0x02, 0x0C, 0x02, 0x7F},
    /* 0x4E 'N' */ {0x7F, 0x04, 0x08, 0x10, 0x7F},
    /* 0x4F 'O' */ {0x3E, 0x41, 0x41, 0x41, 0x3E},
    /* 0x50 'P' */ {0x7F, 0x09, 0x09, 0x09, 0x06},
    /* 0x51 'Q' */ {0x3E, 0x41, 0x51, 0x21, 0x5E},
    /* 0x52 'R' */ {0x7F, 0x09, 0x19, 0x29, 0x46},
    /* 0x53 'S' */ {0x46, 0x49, 0x49, 0x49, 0x31},
    /* 0x54 'T' */ {0x01, 0x01, 0x7F, 0x01, 0x01},
    /* 0x55 'U' */ {0x3F, 0x40, 0x40, 0x40, 0x3F},
    /* 0x56 'V' */ {0x1F, 0x20, 0x40, 0x20, 0x1F},
    /* 0x57 'W' */ {0x7F, 0x20, 0x18, 0x20, 0x7F},
    /* 0x58 'X' */ {0x63, 0x14, 0x08, 0x14, 0x63},
    /* 0x59 'Y' */ {0x03, 0x04, 0x78, 0x04, 0x03},
    /* 0x5A 'Z' */ {0x61, 0x51, 0x49, 0x45, 0x43},
    /* 0x5B '[' */ {0x00, 0x7F, 0x41, 0x41, 0x00},
    /* 0x5C '\' */ {0x02, 0x04, 0x08, 0x10, 0x20},
    /* 0x5D ']' */ {0x00, 0x41, 0x41, 0x7F, 0x00},
    /* 0x5E '^' */ {0x04, 0x02, 0x01, 0x02, 0x04},
    /* 0x5F '_' */ {0x40, 0x40, 0x40, 0x40, 0x40},
    /* 0x60 '`' */ {0x00, 0x01, 0x02, 0x04, 0x00},
    /* 0x61 'a' */ {0x20, 0x54, 0x54, 0x54, 0x78},
    /* 0x62 'b' */ {0x7F, 0x48, 0x44, 0x44, 0x38},
    /* 0x63 'c' */ {0x38, 0x44, 0x44, 0x44, 0x20},
    /* 0x64 'd' */ {0x38, 0x44, 0x44, 0x48, 0x7F},
    /* 0x65 'e' */ {0x38, 0x54, 0x54, 0x54, 0x18},
    /* 0x66 'f' */ {0x08, 0x7E, 0x09, 0x01, 0x02},
    /* 0x67 'g' */ {0x0C, 0x52, 0x52, 0x52, 0x3E},
    /* 0x68 'h' */ {0x7F, 0x08, 0x04, 0x04, 0x78},
    /* 0x69 'i' */ {0x00, 0x44, 0x7D, 0x40, 0x00},
    /* 0x6A 'j' */ {0x20, 0x40, 0x44, 0x3D, 0x00},
    /* 0x6B 'k' */ {0x7F, 0x10, 0x28, 0x44, 0x00},
    /* 0x6C 'l' */ {0x00, 0x41, 0x7F, 0x40, 0x00},
    /* 0x6D 'm' */ {0x7C, 0x04, 0x18, 0x04, 0x78},
    /* 0x6E 'n' */ {0x7C, 0x08, 0x04, 0x04, 0x78},
    /* 0x6F 'o' */ {0x38, 0x44, 0x44, 0x44, 0x38},
    /* 0x70 'p' */ {0x7C, 0x14, 0x14, 0x14, 0x08},
    /* 0x71 'q' */ {0x08, 0x14, 0x14, 0x18, 0x7C},
    /* 0x72 'r' */ {0x7C, 0x08, 0x04, 0x04, 0x08},
    /* 0x73 's' */ {0x48, 0x54, 0x54, 0x54, 0x20},
    /* 0x74 't' */ {0x04, 0x3F, 0x44, 0x40, 0x20},
    /* 0x75 'u' */ {0x3C, 0x40, 0x40, 0x20, 0x7C},
    /* 0x76 'v' */ {0x1C, 0x20, 0x40, 0x20, 0x1C},
    /* 0x77 'w' */ {0x3C, 0x40, 0x30, 0x40, 0x3C},
    /* 0x78 'x' */ {0x44, 0x28, 0x10, 0x28, 0x44},
    /* 0x79 'y' */ {0x0C, 0x50, 0x50, 0x50, 0x3C},
    /* 0x7A 'z' */ {0x44, 0x64, 0x54, 0x4C, 0x44},
    /* 0x7B '{' */ {0x00, 0x08, 0x36, 0x41, 0x00},
    /* 0x7C '|' */ {0x00, 0x00, 0x7F, 0x00, 0x00},
    /* 0x7D '}' */ {0x00, 0x41, 0x36, 0x08, 0x00},
    /* 0x7E '~' */ {0x08, 0x04, 0x08, 0x10, 0x08},
    /* 0x7F DEL */ {0x00, 0x00, 0x00, 0x00, 0x00},
};

/* ---- Doi chieu panel qua MISO ------------------------------------------- */

/*
 * ST7796 tra ve 3 byte ID khi gui lenh 0x04 (RDDID): 0x00, 0x77, 0x96.
 * Bien duoi day KHONG static de doc duoc qua ST-Link trong luc MCU dang chay
 * (`-r32 <addr> 1`). Neu ca 4 byte deu 0x00 hoac 0xFF thi panel khong tra loi
 * — tin hieu khong toi duoc panel (sai day/sai chan), va moi thay doi trong
 * init sequence deu vo nghia. Neu thay 00 77 96 thi panel song, loi nam trong
 * chuoi khoi tao.
 */
volatile uint8_t g_tft_id[4];
volatile uint8_t g_tft_probe_done;

static void tft_probe_id(void) {
    uint8_t cmd = 0x04u;
    uint8_t tx[4] = {0xFFu, 0xFFu, 0xFFu, 0xFFu}; /* dummy clock day byte ra */
    uint8_t rx[4] = {0u, 0u, 0u, 0u};

    dc_cmd();
    cs_low();
    (void)HAL_SPI_Transmit(&hspi2, &cmd, 1u, 50u);
    dc_data();
    (void)HAL_SPI_TransmitReceive(&hspi2, tx, rx, 4u, 200u);
    cs_high();

    for (int i = 0; i < 4; i++) {
        g_tft_id[i] = rx[i];
    }
    g_tft_probe_done = 1u;
}

/* ---- Khoi tao ----------------------------------------------------------- */

bool tft_init(void) {
    /* Reset cung. */
    HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_RESET);
    HAL_Delay(20);
    HAL_GPIO_WritePin(LCD_RST_GPIO_Port, LCD_RST_Pin, GPIO_PIN_SET);
    HAL_Delay(120);

    /* Doi chieu panel truoc khi gui bat ky lenh khoi tao nao. */
    tft_probe_id();

    write_cmd(ST_SWRESET);
    HAL_Delay(10);
    write_cmd(ST_SLPOUT);
    HAL_Delay(120);

    /*
     * Chuoi khoi tao duoi day DUOC CHEP NGUYEN VAN tu project da chay duoc tren
     * dung module 3.5" nay:
     *   D:\STM32IDE\Test_Screen\Core\Src\lcd_spi.c, ham LCD_Init()
     * (ban do da ve duoc nen do + ngoi sao vang tren panel that).
     *
     * Khac biet so voi ban chen tay truoc do trong repo — va la ly do ban do
     * khong hien gi:
     *
     *   1. THIEU `0xC0` (PWCTRL1) = {0x80, 0x64}. Khong co no thi dien ap
     *      VGH/VGL khong duoc dat; panel khong the hien hinh du da gui DISPON.
     *   2. `0xE8` (PWCTRL3 / power sequence) phai la 2 byte {0x40, 0x8A};
     *      ban cu chi gui 1 byte nen byte thu 2 bi panel hieu la lenh roi rac.
     *   3. THIEU `0xF0 = 0x3C` truoc `0xF0 = 0x69`. Day la buoc thoat khoi che
     *      do lenh mo rong mot cach dung dan truoc khi khoa lai.
     *   4. Gamma phai dung bo cua ban chay duoc, khong phai bo "tham khao".
     *   5. Khong gui `0x13` (NORMAL MODE ON) — ban chay duoc khong gui, va
     *      ST7796 sau SWRESET da o normal mode.
     */
    write_reg8(0xF0, 0xC3); /* Command Set Control: bat key */
    write_reg8(0xF0, 0x96); /* mo khoa lenh mo rong */
    write_reg8(0x36, ST_MADCTL_VALUE); /* MADCTL */
    write_reg8(0x3A, ST_COLMOD_VALUE); /* COLMOD: RGB565 */
    write_reg8(0xB4, 0x01);            /* INVCTRL */

    {
        static const uint8_t disctrl[2] = {0x80, 0x02}; /* B6: 2 byte */
        write_cmd_args(0xB6, disctrl, sizeof(disctrl));
    }
    {
        static const uint8_t pwctrl1[2] = {0x80, 0x64}; /* C0: THIEU o ban cu */
        write_cmd_args(0xC0, pwctrl1, sizeof(pwctrl1));
    }
    write_reg8(0xC1, 0x13); /* PWCTRL2 */
    write_reg8(0xC5, 0x1A); /* VCOM (ban chay duoc dung 0x1A, khong phai 0x1F) */
    {
        static const uint8_t pwseq[2] = {0x40, 0x8A}; /* E8: 2 byte */
        write_cmd_args(0xE8, pwseq, sizeof(pwseq));
    }
    {
        /* Gamma cua ban da chay duoc tren dung module nay. */
        static const uint8_t gamma_pos[] = {0xF0, 0x09, 0x13, 0x12, 0x12, 0x2B, 0x3C,
                                            0x44, 0x4B, 0x1B, 0x18, 0x17, 0x23, 0x24};
        static const uint8_t gamma_neg[] = {0xF0, 0x09, 0x13, 0x0C, 0x0D, 0x27, 0x3B,
                                            0x44, 0x4D, 0x0B, 0x17, 0x17, 0x23, 0x24};
        write_cmd_args(0xE0, gamma_pos, sizeof(gamma_pos));
        write_cmd_args(0xE1, gamma_neg, sizeof(gamma_neg));
    }

    write_reg8(0xF0, 0x3C); /* disable command 2 — THIEU o ban cu */
    write_reg8(0xF0, 0x69); /* khoa lai command set */

    write_cmd(ST_INVON);
    write_cmd(ST_DISPON);
    HAL_Delay(120);

    tft_backlight(true);
    tft_fill(TFT_BLACK);
    return true;
}

void tft_backlight(bool on) {
    HAL_GPIO_WritePin(LED_GPIO_Port, LED_Pin, on ? GPIO_PIN_SET : GPIO_PIN_RESET);
}

/* ---- Ve ---------------------------------------------------------------- */

void tft_fill(uint16_t color) { tft_fill_rect(0, 0, TFT_W, TFT_H, color); }

void tft_fill_rect(int x, int y, int w, int h, uint16_t color) {
    if (w <= 0 || h <= 0) {
        return;
    }
    /* Cat theo bien man. */
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > TFT_W) {
        w = TFT_W - x;
    }
    if (y + h > TFT_H) {
        h = TFT_H - y;
    }
    if (w <= 0 || h <= 0) {
        return;
    }

    set_window_open(x, y, w, h);

    /*
     * Gui theo tung khoi 64 pixel de giam so lan goi HAL_SPI_Transmit ma van
     * khong can cap phat bo dem 15 360 byte tren stack (DTCMRAM chi 128 KB).
     */
    uint8_t chunk[128];
    /*
     * 128 byte = 64 pixel RGB565. Truoc day vong lap dung `i < 64` buoc 2, tuc
     * chi ghi 32 pixel dau (chunk[0..63]) trong khi vong gui ben duoi gui toi
     * `pixels * 2` = 128 byte khi pixels = 64. Nua sau cua `chunk` vi vay la
     * RAC TREN STACK: moi dai 64 pixel ra 32 pixel dung mau + 32 pixel nhieu.
     * Man hinh hien dung mau o nua trai moi o va nhieu o nua phai.
     */
    for (int i = 0; i < 128; i += 2) {
        chunk[i] = (uint8_t)(color >> 8);
        chunk[i + 1] = (uint8_t)(color & 0xFF);
    }

    int total = w * h;
    int sent = 0;
    /*
     * CS da THAP tu set_window_open() va DC da la data: gui lien mach khong
     * keo CS len giua cac khoi, chi ha khi het.
     */
    while (sent < total) {
        int pixels = total - sent;
        if (pixels > 64) {
            pixels = 64;
        }
        (void)HAL_SPI_Transmit(&hspi2, chunk, (uint16_t)(pixels * 2), 500);
        sent += pixels;
    }
    cs_high();
}

void tft_draw_rect(int x, int y, int w, int h, uint16_t color) {
    tft_fill_rect(x, y, w, 1, color);
    tft_fill_rect(x, y + h - 1, w, 1, color);
    tft_fill_rect(x, y, 1, h, color);
    tft_fill_rect(x + w - 1, y, 1, h, color);
}

int tft_draw_text(int x, int y, const char *text, uint16_t fg, uint16_t bg, uint8_t scale) {
    if (text == NULL || scale == 0u) {
        return 0;
    }
    int cursor = x;
    for (const char *p = text; *p != '\0'; p++) {
        unsigned char code = (unsigned char)*p;
        if (code < 0x20u || code > 0x7Fu) {
            code = '?';
        }
        const uint8_t *glyph = font5x7[code - 0x20u];

        for (int col = 0; col < 5; col++) {
            uint8_t bits = glyph[col];
            for (int row = 0; row < 7; row++) {
                bool on = ((bits >> row) & 0x01u) != 0u;
                tft_fill_rect(cursor + col * scale, y + row * scale, scale, scale,
                              on ? fg : bg);
            }
        }
        cursor += 6 * scale; /* 5 cot + 1 cot khoang trang */
    }
    return cursor - x;
}

/* ---- API cho LVGL port (DMA) -------------------------------------------- */

void tft_begin_write_area(int x, int y, int w, int h) {
    if (w <= 0 || h <= 0) {
        return;
    }
    /* Cat theo bien man — LVGL da cat, day la chan an toan thu 2. */
    if (x < 0) {
        w += x;
        x = 0;
    }
    if (y < 0) {
        h += y;
        y = 0;
    }
    if (x + w > TFT_W) {
        w = TFT_W - x;
    }
    if (y + h > TFT_H) {
        h = TFT_H - y;
    }
    if (w <= 0 || h <= 0) {
        return;
    }

    /*
     * CS giu THAP khi tra ve, DC da o che do data, lenh RAMWR da gui.
     * Nguoi goi (flush_cb) gui pixel bang DMA roi moi cs_high() thong qua
     * callback DMA.
     */
    set_window_open(x, y, w, h);
}

void tft_blit_area(int x, int y, int w, int h, const uint8_t *pixels) {
    if (pixels == NULL || w <= 0 || h <= 0) {
        return;
    }

    /* Cat theo bien man, va dich con tro pixel tuong ung. */
    if (x < 0) {
        pixels += (size_t)(-x) * 2u;
        w += x;
        x = 0;
    }
    if (y < 0) {
        pixels += (size_t)(-y) * (size_t)TFT_W * 2u;
        h += y;
        y = 0;
    }
    if (x + w > TFT_W) {
        w = TFT_W - x;
    }
    if (y + h > TFT_H) {
        h = TFT_H - y;
    }
    if (w <= 0 || h <= 0) {
        return;
    }

    set_window_open(x, y, w, h);

    /*
     * Gui theo khoi 64 pixel: 128 byte tren stack.

     * Duong nay la FALLBACK khi DMA khong dung duoc (buffer khong o RAM_D1,
     * hoac HAL_SPI_Transmit_DMA tra loi). Cham hon DMA nhung van dung hinh.
     */
    uint32_t total = (uint32_t)w * (uint32_t)h * 2u;
    uint32_t sent = 0;
    while (sent < total) {
        uint32_t chunk = total - sent;
        if (chunk > 128u) {
            chunk = 128u;
        }
        (void)HAL_SPI_Transmit(&hspi2, (uint8_t *)(pixels + sent), (uint16_t)chunk, 500u);
        sent += chunk;
    }
    cs_high();
}
