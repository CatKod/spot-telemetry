/**
 * @file app.c
 * @brief Vong lap ung dung STM32H7.
 *
 * Nhip:
 *   - 10 ms: servo tick, uart tx pump, nhan frame
 *   - 100 ms: quet 10 cam bien IR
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
#include "lv_port_disp.h"
#include "parking_core.h"
#include "rc522.h"
#include "servo.h"
#include "slot_io.h"
#include "tft_st7796.h"
#include "uart_link.h"
#include "uart_ndjson.h"
#include "ui.h"

/* ---- Chu ky ------------------------------------------------------------- */
#define TICK_SLOT_MS      100u
#define TICK_RFID_MS      500u
#define TICK_REDRAW_MS    1000u
#define TICK_HEARTBEAT_MS 10000u
/*
 * Thoi gian "khoa" mot UID sau khi da bao len S3 — chong gui lap.
 *
 * The nam yen tren dau doc (khong rut ra) thi `rc522_read_uid()` doc duoc
 * moi ~800 ms. Khong co moc nay, H7 bao lap lien tuc va S3 (ban truoc)
 * ghi de yeu cau OCR dang cho. Xem comment dai trong vong lap `app_run()`.
 *
 * 3000 ms > `OCR_TIMEOUT_MS` cua S3 (8000 ms)? KHONG — nen o day con mot
 * luat nua: UID doi thi luon gui, bat ke moc. Nho vay mot the khac quet
 * trong luc dang cho OCR van duoc S3 xu ly dung (S3 tu bo qua neu dang
 * pending — xem `app_gateway.c`), va UID cu ap lai sau 3 s van duoc tinh
 * la luot moi. Moc nay chi chan truong hop xau nhat: cung mot the nam im
 * tren dau doc va bi doc lai moi 800 ms.
 *
 * 3000 ms (khong phai 8000) vi day la nguong CAM co the coi la "nguoi dung
 * co y quet lai", khong phai "the van dang nam do".
 */
#define RFID_REARM_MS     3000u
/*
 * Gui lai `slots` dinh ky du KHONG doi trang thai.
 *
 * Truoc day H7 chi gui khi `!parking_equal(prev, state)`, tuc la mot lan luc
 * trang thai doi. He qua that: S3 nap lai (hoac reset do watchdog) trong khi
 * H7 van chay thi S3 khong bao gio nhan duoc `slots` — no giu `free_count`
 * khoi tao mai mai, va ca `slots/state` tren MQTT lan `ctx` cho P4 deu sai
 * cho toi khi co ai do cham vao 1 cam bien. Gui lai moi 5 s bien duong day
 * thanh nguon su that tu phuc hoi.
 */
#define TICK_SLOTS_REFRESH_MS 5000u

/* ---- Trang thai --------------------------------------------------------- */
static parking_state_t s_state;
static parking_state_t s_drawn;
static bool s_drawn_init;

static bool s_servo_open;

static uint32_t s_last_slot_ms;
static uint32_t s_last_rfid_ms;
static uint32_t s_last_redraw_ms;
static uint32_t s_last_hb_ms;
static uint32_t s_last_slots_tx_ms;
static uint32_t s_boot_ms;

static char s_rfid_uid[24];
static bool s_rfid_ready;

/*
 * Hysteresis RFID — xem comment dai trong vong lap `app_run()`.
 *
 * `s_last_sent_uid` la UID cua lan GUI gan nhat; `s_last_rfid_sent_ms` la moc
 * thoi gian cua lan do. Hai bien nay chi phuc vu viec chan gui lap, khong
 * tham gia giao thuc.
 */
static char s_last_sent_uid[24];
static uint32_t s_last_rfid_sent_ms;

/* Buffer tinh cho frame gui di — xem ghi chu trong uart_link.c. */
static char s_tx_line[UART_NDJSON_MAX_LINE];

/* ---- Man hinh ----------------------------------------------------------- */

/*
 * Giao dien: EEZ Studio, xem `firmware/stm32h7/ui/design.eez-project`.
 *
 * Toan bo bo cuc (header, KPI, luoi 10 o, the thong bao) nam trong
 * `ui/src/ui/screens.c` do EEZ sinh ra. File nay CHI cap nhat du lieu vao
 * widget — khong tu ve pixel nao.
 *
 * Ten widget lay tu `screens.h` (struct `objects`): h7_free_num, h7_occ_bar,
 * h7_gate_lbl, h7_slot_1..10, h7_msg_title, h7_msg_plate, h7_msg_hint.
 *
 * Ve lai: LVGL 9 chi invalidate vung widget thay doi, nen dat 1 o chi day
 * dung vung o do qua DMA — xem `Core/Src/lv_port_disp.c`.
 */

/* Mau chu cua o do, lay theo design token cua EEZ (Light Theme). */
#define COL_FREE_TEXT 0x065F46u /* C.freeText  #065f46 */
#define COL_BUSY_TEXT 0x991B1Bu /* C.busyText  #991b1b */

/*
 * Mau nen + mau vien cua o do, CUNG lay tu design token EEZ.
 *
 * Truoc day chi cap nhat MAU CHU, con nen/vien lay tu gia tri luc design.
 * Do la nguyen nhan "vien do nhung chu Trống / bo dem 10 / 10": ban design
 * co 4 o demo trang thai do, EEZ export nguyen vao code, va `update_slot()`
 * khong ghi de nen/vien nen chung dung yen mai.
 *
 * Nay ca 4 thuoc tinh (nen, vien, mau chu, text) deu do `update_slot()` ghi
 * tu CUNG mot gia tri `occupied` — khong con duong nao de lech.
 */
#define COL_FREE_BG 0xECFDF5u     /* C.freeBg     #ecfdf5 */
#define COL_BUSY_BG 0xFEF2F2u     /* C.busyBg     #fef2f2 */
#define COL_FREE_BORDER 0x10B981u /* C.freeBorder #10b981 */
#define COL_BUSY_BORDER 0xEF4444u /* C.busyBorder #ef4444 */

static lv_obj_t *slot_objs[PARKING_SLOT_COUNT] = {
    NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL, NULL,
};
static bool s_slot_objs_ready;

/*
 * Lay con label trong 1 o do.
 *
 * `h7_slot_N` la container co 2 con: label so (index 0) va label trang thai
 * (index 1) — xem `buildDashboard()` trong tools/eez/gen-h7-tft-ui.js.
 */
static lv_obj_t *slot_state_label(int index) {
    if (index < 0 || index >= PARKING_SLOT_COUNT || slot_objs[index] == NULL) {
        return NULL;
    }
    return lv_obj_get_child(slot_objs[index], 1);
}

static void slot_objs_init(void) {
    slot_objs[0] = objects.h7_slot_1;
    slot_objs[1] = objects.h7_slot_2;
    slot_objs[2] = objects.h7_slot_3;
    slot_objs[3] = objects.h7_slot_4;
    slot_objs[4] = objects.h7_slot_5;
    slot_objs[5] = objects.h7_slot_6;
    slot_objs[6] = objects.h7_slot_7;
    slot_objs[7] = objects.h7_slot_8;
    slot_objs[8] = objects.h7_slot_9;
    slot_objs[9] = objects.h7_slot_10;
    s_slot_objs_ready = true;
}

/*
 * Cap nhat o do `index` (0-based) — GHI DU 4 THUOC TINH tu MOT gia tri.
 *
 * Nen, vien, mau chu va text deu duoc set o day (khong chi mau chu nhu ban
 * cu). Neu chi set mau chu thi nen/vien lay tu luc design va co the lech
 * vinh vien — do chinh la loi "o 04 doi sang Co xe nhung vien van xanh".
 */
static void update_slot(int index, bool occupied) {
    if (index < 0 || index >= PARKING_SLOT_COUNT || slot_objs[index] == NULL) {
        return;
    }

    lv_obj_t *cell = slot_objs[index];
    lv_obj_t *label = slot_state_label(index);

    /* (a) nen + vien cua o */
    lv_obj_set_style_bg_color(cell, lv_color_hex(occupied ? COL_BUSY_BG : COL_FREE_BG), 0);
    lv_obj_set_style_border_color(cell, lv_color_hex(occupied ? COL_BUSY_BORDER : COL_FREE_BORDER), 0);

    /* (b) chu + mau chu cua nhan trang thai */
    if (label != NULL) {
        lv_label_set_text_static(label, occupied ? "Có xe" : "Trống");
        lv_obj_set_style_text_color(label, lv_color_hex(occupied ? COL_BUSY_TEXT : COL_FREE_TEXT), 0);
    }
}

static void update_gate_badge(void) {
    if (objects.h7_gate_lbl == NULL) {
        return;
    }
    lv_label_set_text_static(objects.h7_gate_lbl, s_servo_open ? "CỔNG: MỞ" : "CỔNG: ĐÓNG");
}

/*
 * Cap nhat bo dem + thanh tien trinh tu CUNG mot `free_count`.
 *
 * Goi tu `sync_slots_from_state()` ben duoi, KHONG goi rieng — de bo dem, thanh
 * va mau tung o khong bao gio duoc ve tu hai lan doc `s_state` khac nhau.
 */
static void update_free_count_from(int free_count) {
    if (objects.h7_free_num != NULL) {
        lv_label_set_text_fmt(objects.h7_free_num, "%d / 10", free_count);
    }
    if (objects.h7_occ_bar != NULL) {
        lv_bar_set_value(objects.h7_occ_bar, PARKING_SLOT_COUNT - free_count, LV_ANIM_OFF);
    }
}

/*
 * Ghi bien so OCR len DONG TIEU DE cua the thong bao tren TFT.
 *
 * Vi sao dong tieu de (`h7_msg_title`) chu khong phai `h7_msg_plate`:
 * `h7_msg_plate` dang hien THE RFID (uid) — theo SPEC, the la khoa chinh mo
 * cong, nen nguoi dung phai thay no. Bien so la du lieu xac thuc them vao.
 * Giong ve giu xe: mot dong ghi the, mot dong ghi bien so.
 *
 * `plate` rong -> tra ve dong mac dinh "CỔNG RA/VÀO - SẴN SÀNG".
 * `plate` khac rong -> "BIỂN SỐ: <plate>".
 */
#define TFT_PLATE_IDLE_VI "CỔNG RA/VÀO - SẴN SÀNG"
/**
 * Dong tieu de trong khoang CAM dang chup + chay OCR (~2-4 giay).
 *
 * Khac dong idle co y: noi cho nguoi dung biet firmware dang lam gi, thay vi de
 * ho tuong he thong dung yen hoac tuong bien so con tren man la cua xe minh.
 */
#define TFT_PLATE_READING_VI "ĐANG ĐỌC BIỂN SỐ..."

static void set_plate_line(const char *plate) {
    if (objects.h7_msg_title == NULL) {
        return;
    }
    if (plate == NULL || plate[0] == '\0') {
        lv_label_set_text_static(objects.h7_msg_title, TFT_PLATE_IDLE_VI);
    } else {
        lv_label_set_text_fmt(objects.h7_msg_title, "BIỂN SỐ: %s", plate);
    }
}

static void update_msg_strip(void) {
    if (objects.h7_msg_plate == NULL) {
        return;
    }
    if (s_rfid_ready && s_rfid_uid[0] != '\0') {
        lv_label_set_text_fmt(objects.h7_msg_plate, "THẺ %s", s_rfid_uid);
        if (objects.h7_msg_hint != NULL) {
            lv_label_set_text_static(objects.h7_msg_hint, "Đã quét thẻ RFID");
        }
        /*
         * Vua quet the -> xoa bien so cua LUOT TRUOC ngay lap tuc.
         *
         * Neu de nguyen, trong 2-4 giay CAM chup + chay OCR, man hinh van hien
         * bien so cua xe vua ra — nguoi dung tuong do la xe minh. Xoa ve dong
         * "DANG DOC..." de thay he thong dang lam viec, va lenh `cmd` tu S3 se
         * dien bien so that khi co.
         */
        if (objects.h7_msg_title != NULL) {
            lv_label_set_text_static(objects.h7_msg_title, TFT_PLATE_READING_VI);
        }
    }
}

/*
 * Dong bo TOAN BO widget tu `s_state` — mot lan doc duy nhat, khong the lech.
 *
 * =====================================================================
 *  VI SAO PHAI DONG BO NGUYEN TU (loi "lech trang thai" da bao)
 * =====================================================================
 *
 * Ban cu:
 *     for (i) if (doi) update_slot(i, ...)     // chi o DOI
 *     update_free_count()                      // doc s_state lan nua
 *
 * Hai he qua:
 *
 * 1. O nao KHONG doi trang thai thi khong bao gio duoc ghi de. Vien/nun cua
 *    no giu nguyen gia tri luc DESIGN (ban thiet ke co 4 o mau do demo), nen
 *    4 o 02/03/07/08 do vinh vien du bo dem bao 10/10 va chu ghi "Trống".
 *
 * 2. `update_free_count()` doc `s_state` lan thu hai — neu `s_state` bi cap
 *    nhat giua hai vong thi so tren man hinh khong khop voi mau vua ve.
 *
 * Nay: mot ham, mot `free_count` tinh tu mot `s_state`, ghi du ca 4 thanh
 * phan (a) nen+vien tung o, (b) chu tung o, (c) bo dem X/10, (d) thanh tien
 * trinh — trong cung mot lan goi. `full` = TRUE khi can ve lai du 10 o (lan
 * dau sau `ui_init()`), FALSE khi chi ve o thuc su doi.
 */
static void sync_slots_from_state(bool full) {
    if (!s_slot_objs_ready) {
        return;
    }

    /* Mot nguon duy nhat cho ca 4 thanh phan. */
    const int free_count = parking_free_count(&s_state);

    for (int i = 0; i < PARKING_SLOT_COUNT; i++) {
        if (full || !s_drawn_init || s_state.occupied[i] != s_drawn.occupied[i]) {
            update_slot(i, s_state.occupied[i]);
        }
    }

    /* (c) + (d) lay tu `free_count` vua tinh, khong doc lai `s_state`. */
    update_free_count_from(free_count);

    s_drawn = s_state;
    s_drawn_init = true;
}

/* Ve lai khi trang thai doi. */
static void redraw_if_changed(void) {
    if (!s_slot_objs_ready) {
        return;
    }
    if (s_drawn_init && parking_equal(&s_state, &s_drawn)) {
        return;
    }
    sync_slots_from_state(false);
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

static void send_rfid(const char *uid, const char *dir) {
    size_t n = ndjson_build_rfid(s_tx_line, sizeof(s_tx_line), uid, dir);
    if (n > 0) {
        (void)uart_link_send(s_tx_line, n);
    }
}

static void send_heartbeat(void) {
    uint32_t uptime = (HAL_GetTick() - s_boot_ms) / 1000u;
    const char *err = "";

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
            /*
             * Hien thi bien so OCR tu ESP32-CAM o DONG TIEU DE.
             *
             * Truong `plate` la du lieu rieng trong contract, KHONG phai
             * `tft_msg`. Ban truoc (c964fd5) nhoi bien so vao `tft_msg` va ghi
             * de ca dong goi y lan dong the — sai cho dat: `tft_msg` mang
             * thong bao nghiep vu ("XIN CHAO - CHAO BAN", "LECH: ..."), bien so
             * la du lieu doc duoc. Tach hai truong thi khong cai nao de cai nao.
             *
             * Goi KHONG DIEU KIEN, ke ca khi `plate` rong: moi lenh `cmd` la
             * mot luot xu ly moi, nen dong tieu de phai phan anh LUOT NAY.
             * Chi cap nhat khi `plate` khac rong se giu lai bien so cua luot
             * truoc khi luot nay OCR loi — man hinh hien bien so cua xe khac.
             */
            set_plate_line(frame->plate);
            if (frame->tft_msg[0] != '\0' && objects.h7_msg_hint != NULL) {
                lv_label_set_text(objects.h7_msg_hint, frame->tft_msg);
            }
            /* Doi mau thanh doc ben trai theo ket qua (xanh = mo, vang = can xem). */
            if (objects.h7_msg_strip != NULL) {
                uint32_t strip_col = COL_FREE_BORDER;
                if (strcmp(frame->tft_color, "RED") == 0) {
                    strip_col = COL_BUSY_BORDER;
                } else if (strcmp(frame->tft_color, "YELLOW") == 0) {
                    strip_col = 0xF59E0Bu;
                }
                lv_obj_set_style_bg_color(objects.h7_msg_strip, lv_color_hex(strip_col), 0);
            }
            update_gate_badge();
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
    s_last_hb_ms = 0;
    s_last_slots_tx_ms = 0;
    s_boot_ms = HAL_GetTick();

    parking_init(&s_state);
    s_drawn_init = false;
    s_servo_open = false;
    s_rfid_ready = false;
    s_rfid_uid[0] = '\0';
    s_last_sent_uid[0] = '\0';
    s_last_rfid_sent_ms = 0;

    servo_init();
    uart_link_init();

    /*
     * Cac ngoai vi duoi day co the vang mat (chua han module) — khong duoc
     * lam chet chuong trinh. Chi ghi nhan trang thai de hien thi.
     */
    s_rfid_ready = rc522_init();

    /*
     * Thu tu bat buoc:
     *   1. tft_init()        — reset + init sequence panel, bat den nen
     *   2. lv_port_disp_init() — lv_init(), tao display, dang ky flush_cb DMA
     *   3. ui_init()         — create_screens() + loadScreen(SCREEN_ID_DASHBOARD)
     *
     * `lv_port_disp_init()` phai sau `tft_init()` vi flush_cb cua LVGL se gui
     * pixel ngay khi screen dau tien duoc load.
     */
    (void)tft_init();
    lv_port_disp_init();
    ui_init();

    slot_objs_init();

    /*
     * Quet lan dau roi EP DONG BO TOAN BO 10 O.
     *
     * `sync_slots_from_state(true)` voi `full = TRUE`: ghi de ca 10 o, ke ca o
     * khong co xe. Khong thep `redraw_if_changed()` o day vi no chi ve o nao
     * khac `s_drawn` — ma luc nay `s_drawn_init` con false nen no se ve het,
     * nhung dung y do hon khi noi thang `full`. Day la buoc xoa moi trang thai
     * con sot tu luc design (4 o do demo).
     */
    slot_io_read(&s_state);
    sync_slots_from_state(true);
    update_gate_badge();
}

/* ---- Vong lap ----------------------------------------------------------- */

void app_run(void) {
    for (;;) {
        uint32_t now = HAL_GetTick();

        /*
         * --- LVGL: xu ly timer + flush vung invalidated ---
         *
         * `lv_timer_handler()` tra ve so ms toi lan timer ke tiep; goi moi
         * vong lap la duoc (no khong busy-wait). Day la noi LVGL gom cac
         * vung thay doi va goi `flush_cb` -> DMA chi day phan can thiet.
         */
        (void)lv_timer_handler();

        /* --- 10 ms: servo + uart --- */
        if (servo_tick()) {
            s_servo_open = false;
            update_gate_badge();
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
                s_last_slots_tx_ms = now;
            }
        }

        /* --- 5 s: gui lai slots du khong doi (de S3 tu phuc hoi sau reset) --- */
        if ((now - s_last_slots_tx_ms) >= TICK_SLOTS_REFRESH_MS) {
            s_last_slots_tx_ms = now;
            send_slots();
        }

        /* --- 500 ms: RFID --- */
        if ((now - s_last_rfid_ms) >= TICK_RFID_MS) {
            s_last_rfid_ms = now;

            if (s_rfid_ready) {
                char uid[RC522_UID_HEX_LEN];
                int n = rc522_read_uid(uid, sizeof(uid));
                if (n > 0) {
                    /*
                     * =========================================================
                     *  HYSTERESIS: chi bao "co the vua quet" MOT LAN
                     * =========================================================
                     *
                     * Truoc day chi co `HAL_Delay(300)` sau moi lan doc duoc
                     * the. The con nam tren dau doc (nguoi dung chua rut ra
                     * khoi tu truong) => vong lap 500 ms doc lai va gui lai
                     * sau ~800 ms, lap lai cho toi khi rut the.
                     *
                     * Hau qua do duoc o phia S3: no nhan rfid lap va (ban
                     * truoc) ghi de yeu cau OCR dang cho, lam CAM chay OCR
                     * nhieu lan va ket qua that bi vut bo. Xem comment dai
                     * trong `firmware/esp32-s3-gateway/main/app_gateway.c`.
                     *
                     * Sua o day — nguon phat: chi gui lai khi UID DOI, hoac
                     * khi da qua `RFID_REARM_MS` ke tu lan gui truoc (the bi
                     * rut ra roi ap lai thi coi la luot moi). `HAL_Delay(300)`
                     * giu nguyen de tranh doc UID khi the dang roi.
                     */
                    if (strcmp(uid, s_last_sent_uid) != 0 ||
                        (now - s_last_rfid_sent_ms) >= RFID_REARM_MS) {
                        strncpy(s_rfid_uid, uid, sizeof(s_rfid_uid) - 1);
                        s_rfid_uid[sizeof(s_rfid_uid) - 1] = '\0';
                        strncpy(s_last_sent_uid, uid, sizeof(s_last_sent_uid) - 1);
                        s_last_sent_uid[sizeof(s_last_sent_uid) - 1] = '\0';
                        s_last_rfid_sent_ms = now;

                        /*
                         * Huong IN/OUT do S3 quyet dinh (no biet trang thai o);
                         * o day chi bao "co the vua quet" voi huong tam thoi.
                         */
                        send_rfid(s_rfid_uid, "IN");
                        update_msg_strip();
                        update_gate_badge();
                    }

                    /*
                     * Cho the roi khoi vung tu truong truoc khi doc lai, neu
                     * khong se gui lap lai moi 500 ms.
                     */
                    HAL_Delay(300);
                } else {
                    /*
                     * Khong con the trong tu truong: xoa moc de lan ap the
                     * tiep theo (ke ca cung UID) duoc coi la luot moi va
                     * duoc gui ngay, khong phai cho `RFID_REARM_MS`.
                     */
                    s_rfid_uid[0] = '\0';
                    s_last_sent_uid[0] = '\0';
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
