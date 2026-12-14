/**
 * @file chatbot_ui.c
 * @brief Lop glue giua UI EEZ Studio (Single Q&A Light Theme) va logic chatbot.
 */
#include "chatbot_ui.h"

#include <stdio.h>
#include <string.h>

#include "chatbot_core.h"
#include "lvgl.h"
#include "screens.h"
#include "ui.h"

static struct {
    bool ready;
    p4_context_t ctx;
} s_ui;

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

void chatbot_ui_apply_context(const p4_context_t *ctx)
{
    if (!s_ui.ready || ctx == NULL) {
        return;
    }
    s_ui.ctx = *ctx;

    char buf[64];
    if (objects.chat_meta != NULL) {
        lv_snprintf(buf, sizeof(buf), "UART: %s  |  %d/%d free",
                    ctx->gate_open ? "OPEN" : "CLOSED", ctx->free_slots, P4_MAX_SLOTS);
        lv_label_set_text(objects.chat_meta, buf);
    }

    lv_obj_t *cells[P4_MAX_SLOTS] = {
        objects.slot_1, objects.slot_2, objects.slot_3, objects.slot_4, objects.slot_5,
        objects.slot_6, objects.slot_7, objects.slot_8, objects.slot_9, objects.slot_10,
    };
    for (int i = 0; i < P4_MAX_SLOTS; i++) {
        lv_obj_t *cell = cells[i];
        if (cell == NULL) continue;
        const bool occupied = (i < ctx->occupied_count) ? ctx->occupied[i] != 0 : false;
        lv_obj_set_style_bg_color(cell, lv_color_hex(occupied ? 0xfef2f2 : 0xecfdf5), LV_PART_MAIN);
        lv_obj_set_style_border_color(cell, lv_color_hex(occupied ? 0xef4444 : 0x10b981), LV_PART_MAIN);
        lv_obj_t *child = lv_obj_get_child(cell, 1);
        if (child != NULL) {
            lv_label_set_text(child, occupied ? "co xe" : "trong");
            lv_obj_set_style_text_color(child, lv_color_hex(occupied ? 0x991b1b : 0x065f46), LV_PART_MAIN);
        }
    }

    if (objects.slots_sub != NULL) {
        lv_snprintf(buf, sizeof(buf), "Cho trong: %d/%d", ctx->free_slots, P4_MAX_SLOTS);
        lv_label_set_text(objects.slots_sub, buf);
    }
    if (objects.slots_bar != NULL) {
        int occ = P4_MAX_SLOTS - ctx->free_slots;
        if (occ < 0) occ = 0;
        if (occ > P4_MAX_SLOTS) occ = P4_MAX_SLOTS;
        lv_bar_set_value(objects.slots_bar, occ, LV_ANIM_OFF);
    }
    lv_obj_t *recents[3] = { objects.recent_1, objects.recent_2, objects.recent_3 };
    for (int i = 0; i < 3; i++) {
        if (recents[i] == NULL) continue;
        lv_label_set_text(recents[i], (i < ctx->recent_in_count && ctx->recent_in[i][0]) ? ctx->recent_in[i] : "--");
    }
    if (objects.set_slots != NULL) {
        lv_snprintf(buf, sizeof(buf), "%d", P4_MAX_SLOTS);
        lv_label_set_text(objects.set_slots, buf);
    }
    if (objects.set_uart != NULL) lv_label_set_text(objects.set_uart, "115200 8N1");
    if (objects.set_sd != NULL) lv_label_set_text(objects.set_sd, "--");
}

void chatbot_ui_init(void)
{
    if (s_ui.ready) return;
    memset(&s_ui.ctx, 0, sizeof(s_ui.ctx));
    s_ui.ctx.free_slots = P4_MAX_SLOTS;

    ui_init();
    s_ui.ready = true;

    if (objects.nav_slots != NULL) lv_obj_add_event_cb(objects.nav_slots, on_nav_slots, LV_EVENT_CLICKED, NULL);
    if (objects.nav_chat != NULL) lv_obj_add_event_cb(objects.nav_chat, on_nav_chat, LV_EVENT_CLICKED, NULL);
    if (objects.nav_chat_settings != NULL) lv_obj_add_event_cb(objects.nav_chat_settings, on_nav_chat, LV_EVENT_CLICKED, NULL);

    chatbot_ui_apply_context(&s_ui.ctx);
}

void chatbot_ui_tick(void)
{
    if (s_ui.ready) ui_tick();
}

bool chatbot_ui_is_ready(void)
{
    return s_ui.ready;
}

void chatbot_ui_show_reply(const char *text)
{
    if (!s_ui.ready || text == NULL || objects.last_reply == NULL) return;
    lv_label_set_text(objects.last_reply, text);
}

void chatbot_ui_show_notice(const char *text)
{
    chatbot_ui_show_reply(text);
}

void chatbot_ui_set_link(const char *state)
{
    if (!s_ui.ready || objects.chat_sub == NULL) return;
    lv_label_set_text(objects.chat_sub, state ? state : "");
}

void chatbot_ui_request_tool(p4_tool_t tool, const char *arg)
{
    (void)tool;
    (void)arg;
    chatbot_ui_show_notice("Waiting for S3 link...");
}
