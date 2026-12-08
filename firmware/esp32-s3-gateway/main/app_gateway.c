/**
 * @file app_gateway.c
 * @brief Bo nao cua ESP32-S3: ghep 3 duong UART + MQTT voi `gateway_core`.
 *
 * Luong chinh:
 *
 *   H7 --slots--> S3  --> MQTT slots/state
 *   H7 --rfid---> S3  --> gateway_core --> cmd --> H7  (mo/dong barrier)
 *                                      --> MQTT gate/event
 *   H7 --trigger-> S3 --> CAM capture --> OCR --> quyet dinh nhu tren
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
/** Cho OCR toi da truoc khi fallback sang RFID. */
#define OCR_TIMEOUT_MS 3000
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
    (void)port_link_p4_send_ctx(mask, s_ctx.free_count, occupied, count,
                                parking_is_full(&s_ctx.state) ? "FULL" : "OPEN");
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

    ESP_LOGI(TAG, "%s uid=%s plate=%s -> %s", dir, uid, d->plate, d->tft_msg);
}

/**
 * Chay quyet dinh cho luot RFID. `dir` do S3 quyet dinh dua vao trang thai bai.
 *
 * H7 khong biet xe dang vao hay ra, nen S3 suy ra: neu con o trong thi luot
 * nay la IN, nguoc lai la OUT. day la xap xi dung cho bai nho va tranh phai
 * dong bo them state.
 */
static void handle_rfid(const char *uid) {
    gw_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.free_slots = s_ctx.free_count;
    ctx.ocr_confidence = 0.0f;

    /*
     * Chua noi Supabase nen khong the xac minh the. Chinh sach tam thoi:
     * the la la (card_known = false) van duoc mo nhung ghi
     * DENIED_MISMATCH de admin xu ly — KHONG tu mo cong cho the la.
     */
    ctx.card_known = false;
    ctx.card_is_master = false;
    ctx.card_is_active = true;

    gw_direction_t dir = (s_ctx.free_count > 0) ? GW_DIR_IN : GW_DIR_OUT;

    gw_decision_t decision;
    gw_decide(dir, &ctx, &decision);
    apply_decision(&decision, dir == GW_DIR_IN ? "IN" : "OUT", uid, 0.0f);
}

/** Xu ly ket qua OCR: quyet dinh mo cong theo bien so doc duoc. */
static void handle_ocr(const char *plate, float conf) {
    gw_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.free_slots = s_ctx.free_count;
    if (plate != NULL) {
        (void)snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "%s", plate);
    }
    ctx.ocr_confidence = conf;
    /* Bien so la duong duy nhat de vao, nen coi nhu the da xac minh. */
    ctx.card_known = (plate != NULL && plate[0] != '\0');
    ctx.card_is_active = true;

    gw_direction_t dir = (s_ctx.free_count > 0) ? GW_DIR_IN : GW_DIR_OUT;
    gw_decision_t decision;
    gw_decide(dir, &ctx, &decision);
    apply_decision(&decision, dir == GW_DIR_IN ? "IN" : "OUT", "", conf);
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

        case NDJSON_GATE_TRIGGER: {
            if (!frame->present) {
                break; /* xe da qua, khong lam gi */
            }
            /*
             * Xe den cong: yeu cau CAM chup. Huong tam thoi la IN (han che
             * nhat la vao); ket qua OCR sau do moi quyet dinh that.
             */
            char req_id[40];
            make_req_id(req_id, sizeof(req_id));
            if (port_link_cam_request_capture(req_id, true)) {
                (void)snprintf(s_pending_req, sizeof(s_pending_req), "%s", req_id);
                (void)snprintf(s_pending_dir, sizeof(s_pending_dir), "%s", "IN");
                s_pending_uid[0] = '\0';
                s_pending_since_ms = now_ms();
                ESP_LOGI(TAG, "gui capture %s cho CAM", req_id);
            } else {
                ESP_LOGW(TAG, "CAM khong san sang, bo qua capture");
            }
            break;
        }

        case NDJSON_RFID:
            /*
             * Neu dang cho OCR thi RFID la duong du phong: huy cho va dung
             * RFID. Neu khong cho, xu ly ngay.
             */
            s_pending_req[0] = '\0';
            handle_rfid(frame->uid);
            break;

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
    if (s_pending_req[0] == '\0' || strcmp(frame->req_id, s_pending_req) != 0) {
        /* Frame cu / khong phai yeu cau dang cho: bo qua. */
        return;
    }
    s_pending_req[0] = '\0';

    if (frame->type == NDJSON_OCR_RESULT) {
        ESP_LOGI(TAG, "OCR: %s (conf %.2f)", frame->plate, (double)frame->conf);
        handle_ocr(frame->plate, frame->conf);
    } else if (frame->type == NDJSON_OCR_ERROR) {
        ESP_LOGW(TAG, "OCR loi: %s -> fallback RFID", frame->error);
        /*
         * Khong mo cong mu quang: doi the RFID. Neu nguoi dung quet the, S3 se
         * xu ly binh thuong.
         */
        send_servo_cmd("CLOSE", "OCR FAIL", "RED", false, 0);
    }
}

/* ---- Nhan lenh tu MQTT -------------------------------------------------- */

static void handle_mqtt_command(const mqtt_gate_command_t *cmd) {
    ESP_LOGI(TAG, "lenh MQTT: %s (%s)", cmd->action, cmd->command_id);

    if (strcmp(cmd->action, "OPEN_SERVO") == 0) {
        send_servo_cmd("OPEN", "ADMIN OPEN", "GREEN", true, 5000);
    } else if (strcmp(cmd->action, "CLOSE_SERVO") == 0) {
        send_servo_cmd("CLOSE", "ADMIN CLOSE", "RED", false, 0);
    } else if (strcmp(cmd->action, "OVERRIDE_ALLOW") == 0) {
        /* Override: mo va ghi nhan la admin cho phep. */
        send_servo_cmd("OPEN", "OVERRIDE", "YELLOW", true, 5000);
        (void)port_mqtt_publish_gate_event("IN", "", "", 0.0f, "OPENED_ADMIN",
                                           cmd->has_session ? cmd->session_id : NULL);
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
            ESP_LOGW(TAG, "CAM khong tra loi, cho the RFID");
            s_pending_req[0] = '\0';
            send_servo_cmd("HOLD", "QUET THE", "YELLOW", false, 0);
        }

        /* 6. Heartbeat */
        if ((now_ms() - last_heartbeat) >= HEARTBEAT_MS) {
            last_heartbeat = now_ms();
            bool h7_online = s_ctx.h7_seen && (now_ms() - s_ctx.h7_last_ms) < H7_TIMEOUT_MS;
            (void)port_mqtt_publish_heartbeat(app_wifi_rssi(), h7_online,
                                              port_link_cam_online(), port_link_p4_online());
        }

        vTaskDelay(pdMS_TO_TICKS(LOOP_PERIOD_MS));
    }
}
