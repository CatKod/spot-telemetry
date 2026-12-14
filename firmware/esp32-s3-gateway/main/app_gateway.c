/**
 * @file app_gateway.c
 * @brief Bo nao cua ESP32-S3: ghep 3 duong UART + MQTT voi `gateway_core`.
 *
 * Luong chinh:
 *
 *   H7 --slots--> S3  --> MQTT slots/state
 *   H7 --rfid---> S3  --> CAM capture --> OCR (hoac fallback RFID) --> gateway_core
 *                                      --> cmd --> H7  (mo/dong barrier)
 *                                      --> MQTT gate/event
 *   broker --gate/command--> S3 --> cmd --> H7
 *   P4 <--ctx--> S3   (chatbot hien thi trang thai bai)
 *
 * Task chay o 20 Hz. Moi thu duoc gom vao 1 vong lap de de doc va de tranh
 * race; chi port_mqtt co task rieng (event handler cua IDF).
 */

#include "app_gateway.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "esp_random.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "gateway_core.h"
#include "gateway_pins.h"
#include "parking_core.h"
#include "port_link_cam.h"
#include "port_link_p4.h"
#include "port_mqtt.h"
#include "port_uart.h"
#include "uart_ndjson.h"

#define TAG "app_gateway"

#define LOOP_PERIOD_MS 50
#define HEARTBEAT_MS 10000
/**
 * Cho OCR toi da truoc khi fallback sang RFID.
 *
 * Do THUC TE tren board (INTEGRATION-REPORT.md luong 2, `GET /ocr`):
 *   stage1_ms = 438   (inference Pass 1)
 *   stage2_ms = 1127  (inference Pass 2 khi Pass 1 < 0.75)
 *
 * Nhung do chi la 2 lan inference. Tong duong di con: capture JPEG (~150 ms)
 * + flash warmup 150 ms + flush 2 frame DMA cu (~66 ms @15 fps) + tien xu ly
 * bien so + decode JPEG + truyen ESP-NOW. Voi ca co flash (xay ra 4/20 ca
 * theo benchmark V3), tong do duoc ~2.6-3.2 s — sat nguong cu 3000 ms nen
 * S3 fallback DUNG LUC ket qua sap ve, va ket qua OCR that bi vut bo.
 *
 * 8000 ms = 2.5x duong dai nhat do duoc: du rong cho board cham (CPU bi
 * chiem boi MJPEG stream, free_dram thap lam arena phai lay tu PSRAM), van
 * du ngan de nguoi dung khong thay "treo". Doi lai: neu CAM chet that, the
 * chi bi cham 8 s roi fallback RFID — chap nhan duoc vi duong fallback van
 * mo cong.
 */
#define OCR_TIMEOUT_MS 8000
/** Bao lau khong co frame tu H7 thi coi la offline. */
#define H7_TIMEOUT_MS 15000

typedef struct {
    parking_state_t state;
    bool h7_seen;
    int64_t h7_last_ms;
    int free_count;
} gateway_ctx_state_t;

static gateway_ctx_state_t s_ctx;

/* Dang cho OCR cho yeu cau nay (rong = khong cho). */
static char s_pending_req[40];
static char s_pending_dir[4];
static char s_pending_uid[GW_MAX_UID];
static int64_t s_pending_since_ms;

static int64_t now_ms(void) { return xTaskGetTickCount() * portTICK_PERIOD_MS; }

/* Trang thai thanh chan, theo doi de bao cho P4.
 *
 * `ctx.gate` trong s3-p4 contract la trang thai THANH CHAN (`OPEN` | `CLOSED`),
 * khong phai trang thai bai. Ban truoc gui `"FULL"` khi bai day — mot gia tri
 * ngoai enum cua contract, nen frame do sai schema. Bai day da co `free=0`
 * dien dat, khong can nhet vao `gate`.
 *
 * Thanh chan tu dong ha sau `hold_ms`, nen day la mot hanh dong hen gio chu
 * khong phai mot co trang thai: `s_barrier_open_until_ms` la thoi diem no ha. */
static int64_t s_barrier_open_until_ms;

static bool barrier_is_open(void) { return s_barrier_open_until_ms > now_ms(); }

/** Danh dau thanh chan vua duoc lenh mo trong `hold_ms`. */
static void note_barrier_opened(long hold_ms) {
    s_barrier_open_until_ms = now_ms() + (hold_ms > 0 ? hold_ms : 5000);
}

/* ---- Tien ich ----------------------------------------------------------- */

/**
 * Sinh command_id dang "c<hex>" — duy nhat trong phien, du ngan de vua
 * `cmd_id[40]` cua frame va contract (max 64 ky tu).
 */
static void make_cmd_id(char *out, size_t out_len) {
    (void)snprintf(out, out_len, "c%08lx", (unsigned long)esp_random());
}

/**
 * Sinh req_id cho frame `capture`.
 *
 * Contract s3-cam bat buoc `^req_[A-Za-z0-9_-]{1,32}$` nen phai co tien to
 * `req_`; khong dung chung duoc voi `make_cmd_id` (cmd_id cua s3-to-h7 khong
 * rang buoc tien to).
 */
static void make_req_id(char *out, size_t out_len) {
    (void)snprintf(out, out_len, "req_%08lx", (unsigned long)esp_random());
}

static void send_servo_cmd(const char *servo, const char *msg, const char *color,
                           bool has_hold, long hold_ms) {
    char cmd_id[40];
    make_cmd_id(cmd_id, sizeof(cmd_id));
    if (!port_uart_send_cmd(UART_H7, servo, msg, color, has_hold, hold_ms, cmd_id)) {
        ESP_LOGW(TAG, "khong gui duoc lenh %s cho H7", servo);
    }
}

/** Phat slots/state tu mask hien tai. */
static void publish_slots(void) {
    char mask[12];
    parking_to_mask(&s_ctx.state, mask, sizeof(mask));
    s_ctx.free_count = parking_free_count(&s_ctx.state);
    (void)port_mqtt_publish_slots(mask, s_ctx.free_count);
}

/** Gui ctx cho P4 de chatbot biet trang thai bai. */
static void push_ctx_to_p4(void) {
    char mask[12];
    parking_to_mask(&s_ctx.state, mask, sizeof(mask));

    uint8_t occupied[PARKING_SLOT_COUNT];
    int count = parking_occupied_list(&s_ctx.state, occupied, PARKING_SLOT_COUNT);

    /* `gate` la trang thai THANH CHAN, khong phai "bai con cho hay khong" —
     * xem chu thich o `s_barrier_open_until_ms`. Bai day da nam trong `free`. */
    (void)port_link_p4_send_ctx(mask, s_ctx.free_count, occupied, count,
                                barrier_is_open() ? "OPEN" : "CLOSED");
}

/* ---- Quyet dinh --------------------------------------------------------- */

/**
 * Ap dung quyet dinh: gui servo cho H7 + phat gate/event.
 *
 * `session_plate` la bien so cua phien dang xu ly (de trong neu la luot vao
 * moi va chua co session).
 */
static void apply_decision(const gw_decision_t *d, const char *dir, const char *uid,
                           float conf) {
    char cmd_id[40];
    make_cmd_id(cmd_id, sizeof(cmd_id));

    char line[UART_NDJSON_MAX_LINE];
    size_t n = gw_build_cmd(d, line, sizeof(line), cmd_id);
    if (n > 0) {
        if (!port_uart_send(UART_H7, line, n)) {
            ESP_LOGW(TAG, "khong gui duoc quyet dinh cho H7");
        }
    }

    (void)port_mqtt_publish_gate_event(dir, uid, d->plate, conf,
                                       d->action == GW_ACTION_OPENED_AUTO
                                           ? "OPENED_AUTO"
                                           : (d->action == GW_ACTION_OPENED_ADMIN
                                                  ? "OPENED_ADMIN"
                                                  : (d->action == GW_ACTION_DENIED_FULL
                                                         ? "DENIED_FULL"
                                                         : "DENIED_MISMATCH")),
                                       NULL);

    /* Barrier moved: P4's ctx should say so before its next scheduled push, so
     * `gate` is current rather than "whatever it was at the last slots change". */
    if (d->open) {
        note_barrier_opened(d->hold_ms);
    }
    push_ctx_to_p4();

    ESP_LOGI(TAG, "%s uid=%s plate=%s -> %s", dir, uid, d->plate, d->tft_msg);
}

/**
 * Chay quyet dinh cho luot RFID. `dir` do S3 quyet dinh dua vao trang thai bai.
 *
 * H7 khong biet xe dang vao hay ra, nen S3 suy ra: neu con o trong thi luot
 * nay la IN, nguoc lai la OUT. day la xap xi dung cho bai nho va tranh phai
 * dong bo them state.
 */
static void handle_rfid_with_ocr(const char *uid, const char *plate, float conf) {
    gw_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.free_slots = s_ctx.free_count;
    if (plate != NULL && plate[0] != '\0') {
        (void)snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "%s", plate);
        ctx.ocr_confidence = conf;
    } else {
        ctx.ocr_confidence = 0.0f;
    }

    /*
     * S3 khong co duong toi Supabase, nen no khong the tra cuu `rfid_cards` de
     * biet the nay co trong DB hay khong. Ban truoc dat `card_known = false`
     * cho MOI the, va hau qua do la `gw_decide` di thang vao nhanh "the khong
     * hop le" — nghia la KHONG the nao mo duoc cong, ke ca the that. Lenh
     * override tu `mqtt-bridge` cuu duoc man demo nhung ghi `DENIED_MISMATCH`
     * vao `gate_events` trong khi barrier van mo: so lieu sai ngay trong DB.
     *
     * Chinh sach dung: S3 la bo dieu khien thoi gian thuc, no quyet dinh theo
     * nhung gi no THAY (bai con cho, OCR khop hay khong); viec xac minh the
     * thuoc ve `mqtt-bridge`, noi co DB va co the gui `OVERRIDE_ALLOW` hoac
     * `CLOSE_SERVO` nguoc lai. Nen o day mot lan quet RFID hop le duoc coi la
     * the dang hoat dong, va mot the bi `mqtt-bridge` biet la vo hieu se duoc
     * dong lai tu phia server.
     */
    ctx.card_known = true;
    ctx.card_is_active = true;
    ctx.card_is_master = gw_is_master_uid(uid);

    gw_direction_t dir = (s_ctx.free_count > 0) ? GW_DIR_IN : GW_DIR_OUT;

    gw_decision_t decision;
    gw_decide(dir, &ctx, &decision);
    apply_decision(&decision, dir == GW_DIR_IN ? "IN" : "OUT", uid, ctx.ocr_confidence);
}

/* ---- Nhan frame tu H7 --------------------------------------------------- */

static void handle_h7_frame(const ndjson_frame_t *frame) {
    s_ctx.h7_seen = true;
    s_ctx.h7_last_ms = now_ms();

    switch (frame->type) {
        case NDJSON_SLOTS: {
            parking_state_t next;
            parking_init(&next);
            if (parking_update_from_mask(&next, frame->mask)) {
                if (!parking_equal(&next, &s_ctx.state)) {
                    s_ctx.state = next;
                    s_ctx.free_count = parking_free_count(&s_ctx.state);
                    publish_slots();
                    push_ctx_to_p4();
                    ESP_LOGI(TAG, "slots: %s (%d trong)", frame->mask, s_ctx.free_count);
                }
            } else {
                ESP_LOGW(TAG, "mask khong hop le: %s", frame->mask);
            }
            break;
        }

        case NDJSON_RFID: {
            /*
             * Khong con cam bien sieu am: quet RFID se kich hoat CAM chup bien so.
             * The Master di thang, khong cho OCR — SPEC.md luong 2 buoc 3:
             * "Neu la the Master -> mo cong ngay khong can cho OCR". Cho OCR
             * o day se lam the cuu ho cham 1-3 giay, dung luc no can nhat.
             */
            if (gw_is_master_uid(frame->uid)) {
                gw_context_t ctx;
                gw_decision_t decision;

                memset(&ctx, 0, sizeof(ctx));
                ctx.free_slots = s_ctx.free_count;
                ctx.card_known = true;
                ctx.card_is_active = true;
                ctx.card_is_master = true;
                gw_decide(GW_DIR_IN, &ctx, &decision);
                apply_decision(&decision, "IN", frame->uid, 0.0f);
                ESP_LOGI(TAG, "the Master %s -> mo cong, bo qua OCR", frame->uid);
                break;
            }

            /*
             * =================================================================
             *  CHAN RFID LAP — bug that lam luong OCR hong
             * =================================================================
             *
             * H7 quet RC522 moi 500 ms va chi `HAL_Delay(300)` sau khi doc
             * duoc the (xem `firmware/stm32h7/Core/Src/app.c`). The con nam
             * tren dau doc => H7 gui lai `rfid` sau ~800 ms.
             *
             * Ban truoc nhan MOI frame `rfid` va ghi de `s_pending_req`. Ba
             * hau qua do duoc:
             *   1. CAM bi yeu cau OCR 2-3 lan lien tiep, moi lan ~1.6 s.
             *   2. Ket qua cua lan dau ve muon thi `strcmp(req_id)` fail nen
             *      bi vut bo (xem `handle_cam_frame`).
             *   3. Lan cuoi cung het `OCR_TIMEOUT_MS` => fallback khong co
             *      bien so, dung luc ket qua that da co trong tay.
             *
             * Chinh sach: dang cho mot yeu cau thi BO QUA moi frame rfid
             * trung. Nguoi dung rut the roi quet lai sau khi yeu cau truoc
             * xong (<= 8 s) thi van duoc phuc vu.
             *
             * So sanh ca UID: neu MOT THE KHAC duoc quet trong luc dang cho
             * thi do la nguoi khac that, va bo qua cung la dung — mot luot
             * OCR chi phuc vu mot the, khong duoc tron ket qua cua the A cho
             * the B.
             */
            if (s_pending_req[0] != '\0') {
                ESP_LOGI(TAG, "dang cho OCR %s cho the %s -> bo qua rfid %s", s_pending_req,
                         s_pending_uid, frame->uid);
                break;
            }

            char req_id[40];
            make_req_id(req_id, sizeof(req_id));
            /*
             * `flash` la GOI Y, khong phai menh lenh — xem docs/edge-ai-ocr-SPEC.md
             * §3.3. Pipeline 2-Pass trong CAM tu quyet dinh bat flash dua tren
             * confidence cua Pass 1 (`OCR_FLASH_RETRY_THRESHOLD = 0.75`).
             *
             * Ban truoc gui cung `true`, nen Pass 1 LUON bat flash: mat loi ich
             * "Pass 1 khong flash" va luon tra gia 150 ms warmup + dong
             * 150-300 mA (nguy co brownout board cap USB).
             *
             * Gui `false`: Pass 1 chup anh tu nhien. Chi khi conf < 0.75 CAM
             * moi tu bat flash cho Pass 2. Do la thiet ke goc cua SPEC.
             */
            if (port_link_cam_request_capture(req_id, false)) {
                (void)snprintf(s_pending_req, sizeof(s_pending_req), "%s", req_id);
                (void)snprintf(s_pending_dir, sizeof(s_pending_dir), "%s",
                               (s_ctx.free_count > 0) ? "IN" : "OUT");
                (void)snprintf(s_pending_uid, sizeof(s_pending_uid), "%s", frame->uid);
                s_pending_since_ms = now_ms();
                ESP_LOGI(TAG, "RFID %s -> gui capture %s cho CAM", frame->uid, req_id);
            } else {
                ESP_LOGW(TAG, "CAM khong san sang, xu ly fallback RFID %s", frame->uid);
                handle_rfid_with_ocr(frame->uid, NULL, 0.0f);
            }
            break;
        }

        case NDJSON_HEARTBEAT: {
            char ack[UART_NDJSON_MAX_LINE];
            int n = snprintf(ack, sizeof(ack), "{\"type\":\"heartbeat_ack\"}");
            if (n > 0) {
                (void)port_uart_send(UART_H7, ack, (size_t)n);
            }
            if (frame->err[0] != '\0') {
                ESP_LOGW(TAG, "H7 bao loi: %s", frame->err);
            }
            break;
        }

        default:
            break;
    }
}

/* ---- Nhan frame tu CAM -------------------------------------------------- */

static void handle_cam_frame(const ndjson_frame_t *frame) {
    /*
     * HEARTBEAT TU CAM: khong phai ket qua OCR, nhung no chung minh duong
     * ESP-NOW thong. Truoc day `port_link_cam_online()` chi dua vao
     * `s_last_frame_ms` — ma bien do chi duoc dat trong `recv_cb` khi frame
     * parse duoc — con phan xu ly o day lai `return` som cho frame khong
     * khop `s_pending_req`, nen CAM hien ra la offline vinh vien.
     *
     * Gio heartbeat la frame hop le: no da cap nhat `s_last_frame_ms` trong
     * callback (nen `cam_online` dung), va o day chi can log.
     */
    if (frame->type == NDJSON_HEARTBEAT) {
        return;
    }

    if (s_pending_req[0] == '\0' || strcmp(frame->req_id, s_pending_req) != 0) {
        /* Frame cu / khong phai yeu cau dang cho: bo qua. */
        return;
    }
    s_pending_req[0] = '\0';

    if (frame->type == NDJSON_OCR_RESULT) {
        ESP_LOGI(TAG, "OCR: %s (conf %.2f) cho RFID %s", frame->plate, (double)frame->conf,
                 s_pending_uid);
        handle_rfid_with_ocr(s_pending_uid, frame->plate, frame->conf);
    } else if (frame->type == NDJSON_OCR_ERROR) {
        ESP_LOGW(TAG, "OCR loi: %s -> fallback RFID %s", frame->error, s_pending_uid);
        handle_rfid_with_ocr(s_pending_uid, NULL, 0.0f);
    }
}

/* ---- Nhan lenh tu MQTT -------------------------------------------------- */

static void handle_mqtt_command(const mqtt_gate_command_t *cmd) {
    ESP_LOGI(TAG, "lenh MQTT: %s (%s)", cmd->action, cmd->command_id);

    if (strcmp(cmd->action, "OPEN_SERVO") == 0) {
        send_servo_cmd("OPEN", "ADMIN OPEN", "GREEN", true, 5000);
        note_barrier_opened(5000);
        push_ctx_to_p4();
    } else if (strcmp(cmd->action, "CLOSE_SERVO") == 0) {
        send_servo_cmd("CLOSE", "ADMIN CLOSE", "RED", false, 0);
        s_barrier_open_until_ms = 0;
        push_ctx_to_p4();
    } else if (strcmp(cmd->action, "OVERRIDE_ALLOW") == 0) {
        /* Override: mo va ghi nhan la admin cho phep. */
        send_servo_cmd("OPEN", "OVERRIDE", "YELLOW", true, 5000);
        note_barrier_opened(5000);
        (void)port_mqtt_publish_gate_event("IN", "", "", 0.0f, "OPENED_ADMIN",
                                           cmd->has_session ? cmd->session_id : NULL);
        push_ctx_to_p4();
    } else {
        ESP_LOGW(TAG, "hanh dong khong ho tro: %s", cmd->action);
    }
}

/* ---- Vong lap ----------------------------------------------------------- */

void app_gateway_run(void) {
    parking_init(&s_ctx.state);
    s_ctx.free_count = PARKING_SLOT_COUNT;
    s_pending_req[0] = '\0';

    int64_t last_heartbeat = 0;

    for (;;) {
        ndjson_frame_t frame;

        /* 1. H7 */
        while (port_uart_poll(UART_H7, &frame)) {
            handle_h7_frame(&frame);
        }

        /* 2. CAM (ESP-NOW hoac UART1) */
        while (port_link_cam_poll(&frame)) {
            handle_cam_frame(&frame);
        }

        /* 3. P4 — tool_req can duoc tra loi bang tool_res */
        while (port_link_p4_poll(&frame)) {
            if (frame.type == NDJSON_TOOL_REQ) {
                (void)port_link_p4_answer_tool(frame.req_id, frame.tool, frame.arg);
            }
        }

        /* 4. MQTT */
        mqtt_gate_command_t cmd;
        while (port_mqtt_poll_command(&cmd)) {
            handle_mqtt_command(&cmd);
        }

        /* 5. Het han cho OCR -> fallback RFID */
        if (s_pending_req[0] != '\0' && (now_ms() - s_pending_since_ms) > OCR_TIMEOUT_MS) {
            ESP_LOGW(TAG, "CAM timeout, fallback RFID %s", s_pending_uid);
            s_pending_req[0] = '\0';
            handle_rfid_with_ocr(s_pending_uid, NULL, 0.0f);
        }

        /* 6. Heartbeat */
        if ((now_ms() - last_heartbeat) >= HEARTBEAT_MS) {
            last_heartbeat = now_ms();
            bool h7_online = s_ctx.h7_seen && (now_ms() - s_ctx.h7_last_ms) < H7_TIMEOUT_MS;
            /* Dem byte H7 de phan biet "day khong thong" (0 byte) voi
             * "co byte nhung frame sai" (> 0 byte ma van offline). */
            ESP_LOGI(TAG, "h7_online=%d rx_bytes_h7=%u rx_bytes_p4=%u", (int)h7_online,
                     port_uart_rx_bytes(UART_H7), port_uart_rx_bytes(UART_P4));
            (void)port_mqtt_publish_heartbeat(app_wifi_rssi(), h7_online,
                                              port_link_cam_online(), port_link_p4_online());
            /* Cung nhip voi heartbeat: `gate` la mot su kien hen gio, nen P4
             * can biet khi thanh chan da tu ha, khong chi khi slots doi. */
            push_ctx_to_p4();
        }

        vTaskDelay(pdMS_TO_TICKS(LOOP_PERIOD_MS));
    }
}
