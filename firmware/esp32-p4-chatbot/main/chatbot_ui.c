/**
 * @file chatbot_ui.c
 * @brief Noi UI (EEZ Studio sinh ra) voi logic chatbot + frame UART S3 <-> P4.
 *
 * Tang nay la lop duy nhat duoc phep sua tay trong phan UI: moi thu trong
 * `ui/src/ui/` la code sinh, chay lai generator se ghi de.
 *
 * Trach nhiem:
 *   - khoi tao UI tren display da co (mipi_dsi_lcd_example_main.c lo display)
 *   - cap nhat header / danh sach o do / bang cau hinh tu `p4_context_t`
 *   - nhan cau hoi tu `chat_input`, chay chatbot_intent + chatbot_reply
 *   - ve bong bong chat: mau xanh cho nguoi dung, xam cho tro ly
 *
 * LƯU Ý: LVGL KHONG thread-safe. Moi ham o day duoc goi tu task LVGL trong
 * `mipi_dsi_lcd_example_main.c`, ben trong `_lock_acquire(&lvgl_api_lock)`.
 */
#include "chatbot_ui.h"

#include <stdio.h>
#include <string.h>

#include "chatbot_core.h"
#include "chatbot_intent.h"
#include "chatbot_reply.h"
#include "lvgl.h"
#include "screens.h"
#include "ui.h"

/* --------------------------------------------------------------- hang so */

#define BUBBLE_MAX 8
#define BUBBLE_W_SELF 300
#define BUBBLE_W_BOT 300
#define BUBBLE_GAP 8
#define CHAT_TOP 72
#define INPUT_H 84
#define LIST_PAD 8

/* --------------------------------------------------------------- trang thai */

typedef struct {
    bool used;
    bool self;
    int16_t top;
    int16_t height;
    lv_obj_t *obj;
} bubble_t;

static struct {
    bool ready;
    bubble_t bubbles[BUBBLE_MAX];
    int bubble_count;
    lv_obj_t *keyboard;
    p4_context_t ctx;
} s_ui;

/* ------------------------------------------------------------- tien ich */

/**
 * Style cho bong bong: nen + ban kinh + padding.
 *
 * Dung `lv_obj_set_style_*` thay vi style tinh de khong dung chung bien voi
 * style sinh ra trong styles.c (tranh ghi de cheo giua cac man).
 */
static void style_bubble(lv_obj_t *obj, bool self)
{
    /* Light Theme: bong nguoi dung mau Teal (#0F766E), tro ly nen trang vien xam nhat */
    lv_obj_set_style_bg_color(obj, lv_color_hex(self ? 0x0f766e : 0xffffff), LV_PART_MAIN);
    lv_obj_set_style_bg_opa(obj, LV_OPA_COVER, LV_PART_MAIN);
    lv_obj_set_style_radius(obj, 14, LV_PART_MAIN);
    lv_obj_set_style_border_width(obj, self ? 0 : 1, LV_PART_MAIN);
    lv_obj_set_style_border_color(obj, lv_color_hex(0xdce4ec), LV_PART_MAIN);
    lv_obj_set_style_pad_all(obj, 12, LV_PART_MAIN);
    lv_obj_set_style_pad_top(obj, 10, LV_PART_MAIN);
    lv_obj_set_style_pad_bottom(obj, 10, LV_PART_MAIN);
    lv_obj_clear_flag(obj, LV_OBJ_FLAG_SCROLLABLE);
}

/** Uoc luong chieu cao can cho doan text: so ky tu / ky tu moi dong. */
static int16_t estimate_height(const char *text, int16_t width, int16_t line_h)
{
    const int16_t chars_per_line = (width - 24) / 7;
    if (chars_per_line <= 0) {
        return line_h + 20;
    }

    int16_t lines = 0;
    const char *p = text;
    while (*p) {
        int16_t used = 0;
        while (*p && *p != '\n' && used < chars_per_line) {
            p++;
            used++;
        }
        if (*p == '\n') {
            p++;
        }
        lines++;
        if (lines >= 6) { /* tran de khong tran vung chat */
            break;
        }
    }
    if (lines == 0) {
        lines = 1;
    }
    return (int16_t)(lines * line_h + 24);
}

/** Day tat ca bong bong len sao cho bong cuoi nam sat day vung chua. */
static void relayout_bubbles(void)
{
    if (!s_ui.ready) {
        return;
    }

    lv_obj_update_layout(objects.chat_list);

    int32_t list_h = lv_obj_get_content_height(objects.chat_list);
    int32_t cursor = LIST_PAD;

    /* Neu tong cao > vung chat, cat bong cu nhat. */
    int32_t total = LIST_PAD;
    for (int i = s_ui.bubble_count - 1; i >= 0; i--) {
        total += s_ui.bubbles[i].height + BUBBLE_GAP;
        if (total > list_h) {
            break;
        }
    }

    int first_visible = 0;
    int32_t sum = LIST_PAD;
    for (int i = s_ui.bubble_count - 1; i >= 0; i--) {
        sum += s_ui.bubbles[i].height + BUBBLE_GAP;
        if (sum > list_h) {
            first_visible = i + 1;
            break;
        }
    }
    if (first_visible > s_ui.bubble_count - 1) {
        first_visible = s_ui.bubble_count - 1;
    }
    if (first_visible < 0) {
        first_visible = 0;
    }

    for (int i = 0; i < s_ui.bubble_count; i++) {
        bubble_t *b = &s_ui.bubbles[i];
        if (!b->used) {
            continue;
        }
        if (i < first_visible) {
            lv_obj_add_flag(b->obj, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_clear_flag(b->obj, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(b->obj, b->self ? (480 - 16 - BUBBLE_W_SELF) : 16, cursor);
        cursor += b->height + BUBBLE_GAP;
    }

    /* Chua vua day: day khoi len de doc tu tren xuong, khong bi trong o day. */
    if (cursor < list_h) {
        int32_t shift = list_h - cursor;
        for (int i = 0; i < s_ui.bubble_count; i++) {
            bubble_t *b = &s_ui.bubbles[i];
            if (!b->used || lv_obj_has_flag(b->obj, LV_OBJ_FLAG_HIDDEN)) {
                continue;
            }
            lv_obj_set_y(b->obj, lv_obj_get_y(b->obj) + shift);
        }
    }
}

/** Them mot bong bong vao cuoi danh sach. */
static void add_bubble(const char *text, bool self)
{
    if (!s_ui.ready || text == NULL || text[0] == '\0') {
        return;
    }

    /* Het cho: xoa bong cu nhat. */
    if (s_ui.bubble_count >= BUBBLE_MAX) {
        bubble_t *old = &s_ui.bubbles[0];
        if (old->used) {
            lv_obj_delete(old->obj);
            old->used = false;
        }
        memmove(&s_ui.bubbles[0], &s_ui.bubbles[1], sizeof(bubble_t) * (BUBBLE_MAX - 1));
        memset(&s_ui.bubbles[BUBBLE_MAX - 1], 0, sizeof(bubble_t));
        s_ui.bubble_count = BUBBLE_MAX - 1;
    }

    const int16_t width = self ? BUBBLE_W_SELF : BUBBLE_W_BOT;
    const int16_t height = estimate_height(text, width, 18);

    lv_obj_t *obj = lv_obj_create(objects.chat_list);
    lv_obj_set_size(obj, width, height);
    style_bubble(obj, self);

    lv_obj_t *lbl = lv_label_create(obj);
    lv_label_set_text(lbl, text);
    lv_label_set_long_mode(lbl, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(lbl, width - 24);
    lv_obj_set_style_text_color(lbl, lv_color_hex(self ? 0xffffff : 0x0f172a), LV_PART_MAIN);
    lv_obj_set_style_text_font(lbl, &lv_font_montserrat_14, LV_PART_MAIN);
    lv_obj_set_pos(lbl, 0, 0);

    bubble_t *b = &s_ui.bubbles[s_ui.bubble_count];
    b->used = true;
    b->self = self;
    b->height = height;
    b->obj = obj;
    s_ui.bubble_count++;

    /* Cuon xuong cuoi. */
    lv_obj_scroll_to_y(objects.chat_list, LV_COORD_MAX, LV_ANIM_ON);
    relayout_bubbles();
}

/* --------------------------------------------------------- cap nhat du lieu */

/** Cap nhat header man chat + bang o do + bang cau hinh tu ctx. */
void chatbot_ui_apply_context(const p4_context_t *ctx)
{
    if (!s_ui.ready || ctx == NULL) {
        return;
    }
    s_ui.ctx = *ctx;

    char buf[48];

    /* --- header man chat --- */
    lv_snprintf(buf, sizeof(buf), "UART: %s  |  %d/%d cho", ctx->gate_open ? "mo" : "dong",
                ctx->free_slots, P4_MAX_SLOTS);
    lv_label_set_text(objects.chat_sub, buf);

    /* --- bang o do --- */
    lv_obj_t *cells[P4_MAX_SLOTS] = {
        objects.slot_1, objects.slot_2, objects.slot_3, objects.slot_4, objects.slot_5,
        objects.slot_6, objects.slot_7, objects.slot_8, objects.slot_9, objects.slot_10,
    };
    for (int i = 0; i < P4_MAX_SLOTS; i++) {
        lv_obj_t *cell = cells[i];
        if (cell == NULL) {
            continue;
        }
        const bool occupied = (i < ctx->occupied_count) ? ctx->occupied[i] != 0 : false;
        lv_obj_set_style_bg_color(cell, lv_color_hex(occupied ? 0xfef2f2 : 0xecfdf5), LV_PART_MAIN);
        lv_obj_set_style_border_color(cell, lv_color_hex(occupied ? 0xef4444 : 0x10b981), LV_PART_MAIN);

        lv_obj_t *child = lv_obj_get_child(cell, 1); /* nhan "trong"/"co xe" */
        if (child != NULL) {
            lv_label_set_text(child, occupied ? "co xe" : "trong");
            lv_obj_set_style_text_color(child, lv_color_hex(occupied ? 0x991b1b : 0x065f46), LV_PART_MAIN);
        }
    }

    lv_snprintf(buf, sizeof(buf), "Cho trong: %d/%d", ctx->free_slots, P4_MAX_SLOTS);
    lv_label_set_text(objects.slots_sub, buf);

    if (objects.slots_bar != NULL) {
        int occupied_total = P4_MAX_SLOTS - ctx->free_slots;
        if (occupied_total < 0) occupied_total = 0;
        if (occupied_total > P4_MAX_SLOTS) occupied_total = P4_MAX_SLOTS;
        lv_bar_set_value(objects.slots_bar, occupied_total, LV_ANIM_OFF);
    }

    lv_obj_t *recents[3] = { objects.recent_1, objects.recent_2, objects.recent_3 };
    for (int i = 0; i < 3; i++) {
        if (recents[i] == NULL) {
            continue;
        }
        if (i < ctx->recent_in_count && ctx->recent_in[i][0] != '\0') {
            lv_label_set_text(recents[i], ctx->recent_in[i]);
        } else {
            lv_label_set_text(recents[i], "--");
        }
    }

    /* --- bang cau hinh --- */
    lv_snprintf(buf, sizeof(buf), "%d", P4_MAX_SLOTS);
    lv_label_set_text(objects.set_slots, buf);
    lv_label_set_text(objects.set_uart, "115200 8N1");
    lv_label_set_text(objects.set_sd, "--");
}

/* --------------------------------------------------------------- xu ly hoi */

/** Gui cau hoi hien tai xuong duong chat (main cung cap ham nay). */
static void submit_question(const char *text)
{
    char normalized[128];
    if (!chat_normalize(text, normalized, sizeof(normalized))) {
        return;
    }

    add_bubble(text, true);

    chat_query_t query;
    chat_parse_query(normalized, &query);

    chat_reply_t reply;
    chat_build_reply(&query, &s_ui.ctx, &reply);

    if (reply.action == CHAT_ACTION_REPLY || reply.action == CHAT_ACTION_REFUSE) {
        add_bubble(reply.reply, false);
        return;
    }

    /* Can du lieu tu S3: bao cho nguoi dung biet dang cho, roi gui tool_req. */
    add_bubble(reply.reply[0] ? reply.reply : "Dang lay du lieu...", false);
    chatbot_ui_request_tool(reply.tool, reply.arg);
}

/** Su kien: bam nut Gui hoac Enter trong o nhap. */static void on_send(lv_event_t *e)
{
    (void)e;
    if (!s_ui.ready || objects.chat_input == NULL) {
        return;
    }
    const char *text = lv_textarea_get_text(objects.chat_input);
    if (text == NULL || text[0] == '\0') {
        return;
    }
    submit_question(text);
    lv_textarea_set_text(objects.chat_input, "");
    if (s_ui.keyboard != NULL) {
        lv_obj_add_flag(s_ui.keyboard, LV_OBJ_FLAG_HIDDEN);
    }
}

/** Su kien: bam vao o nhap -> hien ban phim ao. */
static void on_input_focus(lv_event_t *e)
{
    (void)e;
    if (s_ui.keyboard == NULL) {
        return;
    }
    lv_obj_clear_flag(s_ui.keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_keyboard_set_textarea(s_ui.keyboard, objects.chat_input);
    lv_keyboard_set_mode(s_ui.keyboard, LV_KEYBOARD_MODE_TEXT_LOWER);
}

/** Su kien: chuyen man giua Chat <-> Ban do bai do. */
static void on_nav_slots(lv_event_t *e)
{
    (void)e;
    loadScreen(SCREEN_ID_SLOTS);
}

static void on_nav_chat(lv_event_t *e)
{
    (void)e;
    loadScreen(SCREEN_ID_CHAT);
}

/* --------------------------------------------------------------- khoi tao */

/** Tao ban phim ao phu toan man (an mac dinh) — LVGL 9 dung lv_keyboard. */
static void create_keyboard(void)
{
    s_ui.keyboard = lv_keyboard_create(lv_screen_active());
    lv_obj_set_size(s_ui.keyboard, 480, 240);
    lv_obj_align(s_ui.keyboard, LV_ALIGN_BOTTOM_MID, 0, 0);
    lv_obj_add_flag(s_ui.keyboard, LV_OBJ_FLAG_HIDDEN);
    lv_obj_add_event_cb(s_ui.keyboard, (lv_event_cb_t)on_send, LV_EVENT_READY, NULL);
    lv_obj_add_event_cb(s_ui.keyboard, (lv_event_cb_t)on_send, LV_EVENT_CANCEL, NULL);
}

void chatbot_ui_init(void)
{
    if (s_ui.ready) {
        return;
    }

    memset(s_ui.bubbles, 0, sizeof(s_ui.bubbles));
    s_ui.bubble_count = 0;
    s_ui.keyboard = NULL;
    memset(&s_ui.ctx, 0, sizeof(s_ui.ctx));
    s_ui.ctx.free_slots = P4_MAX_SLOTS;

    ui_init();
    s_ui.ready = true;

    /* Xoa 3 bong bong mau do generator sinh ra (phai goi SAU ui_init()). */
    if (objects.chat_list != NULL) {
        lv_obj_clean(objects.chat_list);
    }

    if (objects.btn_send != NULL) {
        lv_obj_add_event_cb(objects.btn_send, (lv_event_cb_t)on_send, LV_EVENT_CLICKED, NULL);
    }
    if (objects.chat_input != NULL) {
        lv_obj_add_event_cb(objects.chat_input, (lv_event_cb_t)on_input_focus, LV_EVENT_FOCUSED, NULL);
    }
    if (objects.nav_slots != NULL) {
        lv_obj_add_event_cb(objects.nav_slots, (lv_event_cb_t)on_nav_slots, LV_EVENT_CLICKED, NULL);
    }
    if (objects.nav_chat != NULL) {
        lv_obj_add_event_cb(objects.nav_chat, (lv_event_cb_t)on_nav_chat, LV_EVENT_CLICKED, NULL);
    }
    if (objects.nav_chat_settings != NULL) {
        lv_obj_add_event_cb(objects.nav_chat_settings, (lv_event_cb_t)on_nav_chat, LV_EVENT_CLICKED, NULL);
    }

    create_keyboard();

    add_bubble("Chao ban. Hoi toi ve cho trong, phi gui xe, hoac vi tri xe cua ban.",
               false);
    chatbot_ui_apply_context(&s_ui.ctx);
}

void chatbot_ui_tick(void)
{
    if (s_ui.ready) {
        ui_tick();
    }
}

bool chatbot_ui_is_ready(void)
{
    return s_ui.ready;
}

void chatbot_ui_show_reply(const char *text)
{
    add_bubble(text, false);
}

void chatbot_ui_show_notice(const char *text)
{
    if (!s_ui.ready || text == NULL) {
        return;
    }
    add_bubble(text, false);
}

void chatbot_ui_set_link(const char *state)
{
    if (!s_ui.ready || objects.chat_sub == NULL) {
        return;
    }
    char buf[64];
    lv_snprintf(buf, sizeof(buf), "%s  |  %d/%d cho", state ? state : "", s_ui.ctx.free_slots,
                P4_MAX_SLOTS);
    lv_label_set_text(objects.chat_sub, buf);
}

/* ------------------------------------------------------ cau noi ra ngoai */

/**
 * Hien thuc yeu cau tool.
 *
 * Chua co duong UART S3 trong ban nay nen chi bao cho nguoi dung biet du lieu
 * chua san sang. Khi noi UART, thay than ham nay (dau file) bang
 * `p4_build_tool_req` + `uart_write_bytes`
 * (xem contracts/uart-protocol/s3-p4.schema.json).
 */
void chatbot_ui_request_tool(p4_tool_t tool, const char *arg)
{
    (void)tool;
    (void)arg;
    chatbot_ui_show_notice("Chua ket noi S3, tam thoi chua co du lieu nay.");
}
