/**
 * @file ui_p4.c
 * @brief Giao dien LVGL 9 cho chatbot P4: bang 10 o do + khung chat.
 *
 * Bo cuc 480x640 chia 2 vung:
 *   - Tren (0..219): tieu de + so cho trong + luoi 10 o (5x2).
 *   - Duoi (220..639): khung chat cuon duoc.
 *
 * Logic nghiep vu KHONG nam o day. File nay chi ve dung nhung gi
 * `chatbot_core` / `chatbot_reply` da quyet dinh.
 */

#include "ui_p4.h"

#include <stdio.h>
#include <string.h>

#include "esp_log.h"
#include "lvgl.h"
#include "port_display.h"

static const char *TAG = "ui_p4";

#define COLOR_BG lv_color_hex(0x101418)
#define COLOR_CARD lv_color_hex(0x1b2430)
#define COLOR_SLOT_FREE lv_color_hex(0x1f7a4c)
#define COLOR_SLOT_TAKEN lv_color_hex(0x8a2f2f)
#define COLOR_ACCENT lv_color_hex(0x4db8ff)
#define COLOR_TEXT lv_color_hex(0xe8eef5)

static lv_obj_t *s_free_label;
static lv_obj_t *s_gate_label;
static lv_obj_t *s_slot_box[P4_MAX_SLOTS];  /* nen cua tung o */
static lv_obj_t *s_slot_idx[P4_MAX_SLOTS];  /* so o */
static lv_obj_t *s_chat_log;
static lv_obj_t *s_hint_label;

/* --- Tao khung trang thai ---------------------------------------------- */

static void create_status_panel(lv_obj_t *parent) {
    lv_obj_t *card = lv_obj_create(parent);
    lv_obj_set_size(card, 460, 200);
    lv_obj_align(card, LV_ALIGN_TOP_MID, 0, 8);
    lv_obj_set_style_bg_color(card, COLOR_CARD, 0);
    lv_obj_set_style_border_width(card, 0, 0);
    lv_obj_set_style_radius(card, 10, 0);
    lv_obj_set_style_pad_all(card, 10, 0);
    lv_obj_clear_flag(card, LV_OBJ_FLAG_SCROLLABLE);

    /* Dong 1: so cho trong + trang thai cong */
    s_free_label = lv_label_create(card);
    lv_obj_set_style_text_color(s_free_label, COLOR_ACCENT, 0);
    lv_obj_set_style_text_font(s_free_label, &lv_font_montserrat_20, 0);
    lv_label_set_text(s_free_label, "Cho trong: --");
    lv_obj_align(s_free_label, LV_ALIGN_TOP_LEFT, 0, 0);

    s_gate_label = lv_label_create(card);
    lv_obj_set_style_text_color(s_gate_label, COLOR_TEXT, 0);
    lv_label_set_text(s_gate_label, "Cong: --");
    lv_obj_align(s_gate_label, LV_ALIGN_TOP_RIGHT, 0, 4);

    /* Luoi 10 o: 5 cot x 2 hang */
    const lv_coord_t cell_w = 84;
    const lv_coord_t cell_h = 64;
    const lv_coord_t gap = 6;
    const lv_coord_t x0 = 0;
    const lv_coord_t y0 = 40;

    for (int i = 0; i < P4_MAX_SLOTS; i++) {
        const int col = i % 5;
        const int row = i / 5;

        lv_obj_t *cell = lv_obj_create(card);
        lv_obj_set_size(cell, cell_w, cell_h);
        lv_obj_set_pos(cell, x0 + col * (cell_w + gap), y0 + row * (cell_h + gap));
        lv_obj_set_style_bg_color(cell, COLOR_SLOT_FREE, 0);
        lv_obj_set_style_border_width(cell, 0, 0);
        lv_obj_set_style_radius(cell, 8, 0);
        lv_obj_clear_flag(cell, LV_OBJ_FLAG_SCROLLABLE);
        s_slot_box[i] = cell;

        lv_obj_t *idx = lv_label_create(cell);
        lv_obj_set_style_text_color(idx, COLOR_TEXT, 0);
        lv_obj_set_style_text_font(idx, &lv_font_montserrat_20, 0);
        char buf[8];
        (void)snprintf(buf, sizeof(buf), "%d", i + 1);
        lv_label_set_text(idx, buf);
        lv_obj_center(idx);
        s_slot_idx[i] = idx;
    }
}

/* --- Tao khung chat ---------------------------------------------------- */

static void create_chat_panel(lv_obj_t *parent) {
    s_chat_log = lv_obj_create(parent);
    lv_obj_set_size(s_chat_log, 460, 360);
    lv_obj_align(s_chat_log, LV_ALIGN_BOTTOM_MID, 0, -8);
    lv_obj_set_style_bg_color(s_chat_log, COLOR_CARD, 0);
    lv_obj_set_style_border_width(s_chat_log, 0, 0);
    lv_obj_set_style_radius(s_chat_log, 10, 0);
    lv_obj_set_style_pad_all(s_chat_log, 10, 0);
    lv_obj_set_flex_flow(s_chat_log, LV_FLEX_FLOW_COLUMN);
    lv_obj_set_flex_align(s_chat_log, LV_FLEX_ALIGN_START, LV_FLEX_ALIGN_START,
                          LV_FLEX_ALIGN_START);
    lv_obj_set_style_pad_row(s_chat_log, 8, 0);
    lv_obj_set_scroll_dir(s_chat_log, LV_DIR_VER);
    lv_obj_set_scrollbar_mode(s_chat_log, LV_SCROLLBAR_MODE_AUTO);

    s_hint_label = lv_label_create(parent);
    lv_obj_set_style_text_color(s_hint_label, lv_color_hex(0x8899aa), 0);
    lv_label_set_text(s_hint_label, "Go cau hoi qua USB-Serial-JTAG");
    lv_obj_align(s_hint_label, LV_ALIGN_TOP_MID, 0, 212);
}

/* --- Them mot bong bong chat ------------------------------------------- */

static void add_bubble(const char *text, bool is_user) {
    if (s_chat_log == NULL || text == NULL) {
        return;
    }

    lv_obj_t *bubble = lv_obj_create(s_chat_log);
    lv_obj_set_width(bubble, 430);
    lv_obj_set_height(bubble, LV_SIZE_CONTENT);
    lv_obj_set_style_bg_color(bubble, is_user ? COLOR_ACCENT : COLOR_BG, 0);
    lv_obj_set_style_bg_opa(bubble, is_user ? LV_OPA_20 : LV_OPA_COVER, 0);
    lv_obj_set_style_border_width(bubble, 0, 0);
    lv_obj_set_style_radius(bubble, 8, 0);
    lv_obj_set_style_pad_all(bubble, 8, 0);
    lv_obj_clear_flag(bubble, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *label = lv_label_create(bubble);
    lv_obj_set_style_text_color(label, COLOR_TEXT, 0);
    lv_label_set_text(label, text);
    lv_label_set_long_mode(label, LV_LABEL_LONG_WRAP);
    lv_obj_set_width(label, 414);
}

static void trim_old_bubbles(void) {
    /* Giu toi da 12 bong bong: 6 cap hoi/dap la du cho mot phien hoi dap. */
    uint32_t n = lv_obj_get_child_count(s_chat_log);
    while (n > 12) {
        lv_obj_delete(lv_obj_get_child(s_chat_log, 0));
        n--;
    }
}

/* --- API cong khai ---------------------------------------------------- */

void ui_p4_create(void) {
    lv_display_t *disp = p4_display_get();
    if (disp == NULL) {
        return;
    }

    lv_obj_t *scr = lv_display_get_screen_active(disp);
    if (scr == NULL) {
        ESP_LOGE(TAG, "khong lay duoc screen active");
        return;
    }
    lv_obj_set_style_bg_color(scr, COLOR_BG, 0);
    lv_obj_set_style_text_color(scr, COLOR_TEXT, 0);
    lv_obj_clear_flag(scr, LV_OBJ_FLAG_SCROLLABLE);

    lv_obj_t *title = lv_label_create(scr);
    lv_obj_set_style_text_color(title, COLOR_ACCENT, 0);
    lv_obj_set_style_text_font(title, &lv_font_montserrat_20, 0);
    lv_label_set_text(title, "Tro ly bai do xe");
    lv_obj_align(title, LV_ALIGN_TOP_MID, 0, -2);

    create_status_panel(scr);
    create_chat_panel(scr);

    ESP_LOGI(TAG, "giao dien san sang");
}

void ui_p4_update_slots(const p4_context_t *ctx) {
    if (ctx == NULL || s_free_label == NULL) {
        return;
    }

    char buf[48];
    (void)snprintf(buf, sizeof(buf), "Cho trong: %d/%d", ctx->free_slots, P4_MAX_SLOTS);
    lv_label_set_text(s_free_label, buf);

    lv_label_set_text(s_gate_label, ctx->gate_open ? "Cong: MO" : "Cong: DONG");

    /* Danh dau o nao dang co xe. */
    bool taken[P4_MAX_SLOTS];
    memset(taken, 0, sizeof(taken));
    for (int i = 0; i < ctx->occupied_count; i++) {
        const int slot = ctx->occupied[i];
        if (slot >= 1 && slot <= P4_MAX_SLOTS) {
            taken[slot - 1] = true;
        }
    }
    for (int i = 0; i < P4_MAX_SLOTS; i++) {
        if (s_slot_box[i] != NULL) {
            lv_obj_set_style_bg_color(s_slot_box[i], taken[i] ? COLOR_SLOT_TAKEN : COLOR_SLOT_FREE,
                                      0);
        }
    }
}

void ui_p4_add_exchange(const char *question, const char *answer) {
    if (question != NULL && question[0] != '\0') {
        add_bubble(question, true);
    }
    if (answer != NULL && answer[0] != '\0') {
        add_bubble(answer, false);
    }
    trim_old_bubbles();
    /* Cuon xuong cuoi de cau tra loi moi luon nhin thay. */
    lv_obj_scroll_to_y(s_chat_log, LV_COORD_MAX, LV_ANIM_OFF);
}

void ui_p4_add_system_line(const char *text) {
    if (text == NULL || text[0] == '\0') {
        return;
    }
    add_bubble(text, false);
    trim_old_bubbles();
    lv_obj_scroll_to_y(s_chat_log, LV_COORD_MAX, LV_ANIM_OFF);
}
