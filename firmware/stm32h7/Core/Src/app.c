/**
 * @file app.c
 * @brief Vong lap ung dung STM32H7.
 *
 * Nhip:
 *   - 10 ms: servo tick, uart tx pump, nhan frame
 *   - 100 ms: quet 10 cam bien IR
 *   - 200 ms: do sieu am (neu bat dau duoc)
 *   - 500 ms: thu doc RFID
 *   - 1000 ms: ve lai man hinh neu co thay doi
 *   - 10 s: gui heartbeat
 *
 * Toan bo logic nghiep vu nam trong `parking_core.c` va `uart_ndjson.c` (da co
 * 86 test tren host). File nay chi dieu phoi I/O.
 */

#include "app.h"

#include <stdio.h>
#include <string.h>

#include "main.h"
#include "parking_core.h"
#include "rc522.h"
#include "servo.h"
#include "slot_io.h"
#include "tft_st7796.h"
#include "uart_link.h"
#include "uart_ndjson.h"
#include "ultrasonic.h"

/* ---- Chu ky ------------------------------------------------------------- */
#define TICK_SLOT_MS      100u
#define TICK_US_MS        200u
#define TICK_RFID_MS      500u
#define TICK_REDRAW_MS    1000u
#define TICK_HEARTBEAT_MS 10000u

/* ---- Trang thai --------------------------------------------------------- */
static parking_state_t s_state;
static parking_state_t s_drawn;
static bool s_drawn_init;

static bool s_servo_open;
static bool s_us_present;
static bool s_us_has_distance;
static int s_us_distance_cm;

static uint32_t s_last_slot_ms;
static uint32_t s_last_us_ms;
static uint32_t s_last_rfid_ms;
static uint32_t s_last_redraw_ms;
static uint32_t s_last_hb_ms;
static uint32_t s_boot_ms;

static char s_rfid_uid[24];
static bool s_rfid_ready;

/* Buffer tinh cho frame gui di — xem ghi chu trong uart_link.c. */
static char s_tx_line[UART_NDJSON_MAX_LINE];

/* ---- Man hinh ----------------------------------------------------------- */

/*
 * Bo cuc 320x480:
 *   y  0.. 40  tieu de + so o trong
 *   y 44..524  10 o, luoi 2 cot x 5 hang, moi o 148x88
 *   y 528..     trang thai chan + RFID + sieu am
 */
#define TILE_W 148
#define TILE_H 88
#define TILE_GAP_X 8
#define TILE_GAP_Y 8
#define GRID_X 8
#define GRID_Y 48

static void draw_header(int free_count, bool full) {
    tft_fill_rect(0, 0, TFT_W, 44, TFT_DBLUE);
    tft_draw_text(8, 6, "SPOT TELEMETRY", TFT_WHITE, TFT_DBLUE, 2);

    char buf[32];
    (void)snprintf(buf, sizeof(buf), "FREE %d/10", free_count);
    tft_draw_text(176, 6, buf, full ? TFT_RED : TFT_GREEN, TFT_DBLUE, 2);
}

static void draw_slot(int index, bool occupied) {
    int col = index % 2;
    int row = index / 2;
    int x = GRID_X + col * (TILE_W + TILE_GAP_X);
    int y = GRID_Y + row * (TILE_H + TILE_GAP_Y);

    uint16_t fill = occupied ? TFT_RED : TFT_GREEN;
    tft_fill_rect(x, y, TILE_W, TILE_H, fill);
    tft_draw_rect(x, y, TILE_W, TILE_H, TFT_WHITE);

    char label[12];
    (void)snprintf(label, sizeof(label), "%d", index + 1);
    tft_draw_text(x + 8, y + 8, label, TFT_WHITE, fill, 3);

    const char *text = occupied ? "FULL" : "FREE";
    tft_draw_text(x + 8, y + 56, text, TFT_WHITE, fill, 2);
}

static void draw_status(void) {
    int y = GRID_Y + 5 * (TILE_H + TILE_GAP_Y) + 4;

    tft_fill_rect(0, y, TFT_W, TFT_H - y, TFT_BLACK);

    tft_draw_text(8, y, s_servo_open ? "GATE: OPEN" : "GATE: CLOSED", TFT_WHITE, TFT_BLACK,
                  2);
    y += 24;

    if (s_us_has_distance) {
        char buf[32];
        (void)snprintf(buf, sizeof(buf), "DIST: %d cm", s_us_distance_cm);
        tft_draw_text(8, y, buf, TFT_WHITE, TFT_BLACK, 1);
    } else {
        tft_draw_text(8, y, "DIST: n/a", TFT_GREY, TFT_BLACK, 1);
    }
    y += 16;

    if (s_rfid_ready && s_rfid_uid[0] != '\0') {
        char buf[32];
        (void)snprintf(buf, sizeof(buf), "RFID: %s", s_rfid_uid);
        tft_draw_text(8, y, buf, TFT_CYAN, TFT_BLACK, 1);
    } else {
        tft_draw_text(8, y, "RFID: --", TFT_GREY, TFT_BLACK, 1);
    }
}

static void redraw_if_changed(void) {
    if (!s_drawn_init || !parking_equal(&s_state, &s_drawn)) {
        int free_count = parking_free_count(&s_state);
        bool full = parking_is_full(&s_state);
        draw_header(free_count, full);
        for (int i = 0; i < PARKING_SLOT_COUNT; i++) {
            draw_slot(i, s_state.occupied[i]);
        }
        s_drawn = s_state;
        s_drawn_init = true;
        draw_status();
    }
}

/* ---- Gui frame ---------------------------------------------------------- */

static void send_slots(void) {
    char mask[12];
    parking_to_mask(&s_state, mask, sizeof(mask));
    int free_count = parking_free_count(&s_state);

    size_t n = ndjson_build_slots(s_tx_line, sizeof(s_tx_line), mask, free_count);
    if (n > 0) {
        (void)uart_link_send(s_tx_line, n);
    }
}

static void send_gate_trigger(bool present) {
    size_t n = ndjson_build_gate_trigger(s_tx_line, sizeof(s_tx_line), present,
                                         s_us_has_distance, s_us_distance_cm);
    if (n > 0) {
        (void)uart_link_send(s_tx_line, n);
    }
}

static void send_rfid(const char *uid, const char *dir) {
    size_t n = ndjson_build_rfid(s_tx_line, sizeof(s_tx_line), uid, dir);
    if (n > 0) {
        (void)uart_link_send(s_tx_line, n);
    }
}

static void send_heartbeat(void) {
    uint32_t uptime = (HAL_GetTick() - s_boot_ms) / 1000u;
    /*
     * Truong `err` de trong khi binh thuong. Khi sieu am chet, bao ro de S3
     * hien thi trong dashboard thay vi coi la binh thuong.
     */
    const char *err = "";
    if (us_timeout_count() > 20u) {
        err = "ultrasonic_timeout";
    }

    size_t n = ndjson_build_heartbeat(s_tx_line, sizeof(s_tx_line), (long)uptime, err);
    if (n > 0) {
        (void)uart_link_send(s_tx_line, n);
    }
}

/* ---- Xu ly frame nhan --------------------------------------------------- */

static void handle_frame(const ndjson_frame_t *frame) {
    switch (frame->type) {
        case NDJSON_CMD: {
            uint32_t hold = frame->has_hold_ms ? (uint32_t)frame->hold_ms : SERVO_HOLD_MS;
            if (strcmp(frame->servo, "OPEN") == 0) {
                servo_open(hold);
                s_servo_open = true;
            } else if (strcmp(frame->servo, "CLOSE") == 0) {
                servo_close();
                s_servo_open = false;
            } else {
                /* HOLD: giu nguyen trang thai. */
            }
            if (frame->tft_msg[0] != '\0') {
                int y = GRID_Y + 5 * (TILE_H + TILE_GAP_Y) + 4 + 72;
                tft_fill_rect(0, y, TFT_W, 24, TFT_BLACK);
                tft_draw_text(8, y, frame->tft_msg, TFT_ORANGE, TFT_BLACK, 2);
            }
            break;
        }
        case NDJSON_HEARTBEAT_ACK:
            /* Khong can xu ly: chi la tin hieu S3 con song. */
            break;
        default:
            break;
    }
}

/* ---- Khoi tao ----------------------------------------------------------- */

void app_init(void) {
    s_boot_ms = HAL_GetTick();

    parking_init(&s_state);
    s_drawn_init = false;
    s_servo_open = false;
    s_us_present = false;
    s_us_has_distance = false;
    s_us_distance_cm = 0;
    s_rfid_ready = false;
    s_rfid_uid[0] = '\0';

    servo_init();
    uart_link_init();

    /*
     * Cac ngoai vi duoi day co the vang mat (chua han module) — khong duoc
     * lam chet chuong trinh. Chi ghi nhan trang thai de hien thi.
     */
    s_rfid_ready = rc522_init();

    (void)tft_init();
    tft_fill(TFT_BLACK);
    tft_draw_text(8, 8, "BOOTING...", TFT_WHITE, TFT_BLACK, 2);

    /* Quet lan dau de man hinh co du lieu truoc khi vong lap chay. */
    slot_io_read(&s_state);
    redraw_if_changed();
}

/* ---- Vong lap ----------------------------------------------------------- */

void app_run(void) {
    for (;;) {
        uint32_t now = HAL_GetTick();

        /* --- 10 ms: servo + uart --- */
        if (servo_tick()) {
            s_servo_open = false;
            draw_status();
        }
        uart_link_tx_pump();

        ndjson_frame_t frame;
        while (uart_link_poll(&frame)) {
            handle_frame(&frame);
        }

        /* --- 100 ms: cam bien IR --- */
        if ((now - s_last_slot_ms) >= TICK_SLOT_MS) {
            s_last_slot_ms = now;

            parking_state_t prev = s_state;
            slot_io_read(&s_state);
            if (!parking_equal(&prev, &s_state)) {
                send_slots();
            }
        }

        /* --- 200 ms: sieu am --- */
        if ((now - s_last_us_ms) >= TICK_US_MS) {
            s_last_us_ms = now;

            us_result_t us;
            if (us_poll(&us)) {
                bool was_present = s_us_present;
                s_us_present = us.present;
                s_us_has_distance = us.has_distance;
                s_us_distance_cm = us.distance_cm;

                /*
                 * Chi gui khi co chuyen trang thai; gui moi 200 ms se lam
                 * nghen duong UART khong can thiet.
                 */
                if (s_us_present != was_present) {
                    send_gate_trigger(s_us_present);
                    draw_status();
                }
            } else {
                (void)us_start();
            }
        }

        /* --- 500 ms: RFID --- */
        if ((now - s_last_rfid_ms) >= TICK_RFID_MS) {
            s_last_rfid_ms = now;

            if (s_rfid_ready) {
                char uid[RC522_UID_HEX_LEN];
                int n = rc522_read_uid(uid, sizeof(uid));
                if (n > 0) {
                    strncpy(s_rfid_uid, uid, sizeof(s_rfid_uid) - 1);
                    s_rfid_uid[sizeof(s_rfid_uid) - 1] = '\0';
                    /*
                     * Huong IN/OUT do S3 quyet dinh (no biet trang thai o);
                     * o day chi bao "co the vua quet" voi huong tam thoi.
                     */
                    send_rfid(s_rfid_uid, "IN");
                    draw_status();

                    /*
                     * Cho the roi khoi vung tu truong truoc khi doc lai, neu
                     * khong se gui lap lai moi 500 ms.
                     */
                    HAL_Delay(300);
                } else {
                    s_rfid_uid[0] = '\0';
                }
            }
        }

        /* --- 1 s: ve lai neu state doi --- */
        if ((now - s_last_redraw_ms) >= TICK_REDRAW_MS) {
            s_last_redraw_ms = now;
            redraw_if_changed();
        }

        /* --- 10 s: heartbeat --- */
        if ((now - s_last_hb_ms) >= TICK_HEARTBEAT_MS) {
            s_last_hb_ms = now;
            send_heartbeat();
        }
    }
}
