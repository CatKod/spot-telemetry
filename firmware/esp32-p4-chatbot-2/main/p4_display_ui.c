/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file p4_display_ui.c
 * @brief Driver man hinh 2.8" MIPI DSI ST7701S (480x640) + LVGL 9.2.2 Light Theme
 *        noi truc tiep voi engine Needle2 va duong UART S3 <-> P4.
 */
#include "p4_display_ui.h"

#include <stdio.h>
#include <string.h>
#include <sys/lock.h>
#include <sys/param.h>
#include <unistd.h>

#include "esp_check.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_st7701.h"
#include "esp_ldo_regulator.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lvgl.h"
#include "port_link_s3.h"
#include "screens.h"
#include "ui.h"

static const char *TAG = "p4_ui";

/* Cau hinh ST7701S WLK2802MIPI-15P-V2 (480x640, RGB888, 1 lane 500 Mbps) */
#define P4_LCD_H_RES              480
#define P4_LCD_V_RES              640
#define P4_LCD_HSYNC              4
#define P4_LCD_HBP                20
#define P4_LCD_HFP                10
#define P4_LCD_VSYNC              4
#define P4_LCD_VBP                14
#define P4_LCD_VFP                8
#define P4_LCD_DPI_CLK_MHZ        16
#define P4_LCD_LANE_NUM           1
#define P4_LCD_LANE_BITRATE_MBPS  500
#define P4_MIPI_LDO_CHAN          3
#define P4_MIPI_LDO_MV            2500

#define P4_LVGL_DRAW_LINES        48
#define P4_LVGL_TICK_MS           2
#define P4_LVGL_STACK_SIZE        (6 * 1024)
#define P4_LVGL_TASK_PRIO         2

#define BUBBLE_MAX                8
#define BUBBLE_W_SELF             300
#define BUBBLE_W_BOT              320
#define BUBBLE_GAP                10
#define LIST_PAD                  12

typedef struct {
    bool used;
    bool self;
    int16_t height;
    lv_obj_t *obj;
} ui_bubble_t;

static _lock_t s_lvgl_lock;
static bool s_ui_ready = false;
static ui_bubble_t s_bubbles[BUBBLE_MAX];
static int s_bubble_count = 0;

static const st7701_lcd_init_cmd_t s_st7701_cmds[] = {
    {0xFF, (uint8_t []){0x77, 0x01, 0x00, 0x00, 0x13}, 5, 0},
    {0xEF, (uint8_t []){0x08}, 1, 0},
    {0xFF, (uint8_t []){0x77, 0x01, 0x00, 0x00, 0x10}, 5, 0},
    {0xC0, (uint8_t []){0x4f, 0x00}, 2, 0},
    {0xC1, (uint8_t []){0x10, 0x0c}, 2, 0},
    {0xC2, (uint8_t []){0x07, 0x14}, 2, 0},
    {0xCC, (uint8_t []){0x10}, 1, 0},
    {0xB0, (uint8_t []){0x0a, 0x18, 0x1e, 0x12, 0x16, 0x0c, 0x0e, 0x0d, 0x0c, 0x29, 0x06, 0x14, 0x13, 0x29, 0x33, 0x1c}, 16, 0},
    {0xB1, (uint8_t []){0x0a, 0x19, 0x21, 0x0a, 0x0c, 0x00, 0x0c, 0x03, 0x03, 0x23, 0x01, 0x0e, 0x0c, 0x27, 0x2b, 0x1c}, 16, 0},
    {0xFF, (uint8_t []){0x77, 0x01, 0x00, 0x00, 0x11}, 5, 0},
    {0xB0, (uint8_t []){0x5d}, 1, 0},
    {0xB1, (uint8_t []){0x61}, 1, 0},
    {0xB2, (uint8_t []){0x84}, 1, 0},
    {0xB3, (uint8_t []){0x80}, 1, 0},
    {0xB5, (uint8_t []){0x4d}, 1, 0},
    {0xB7, (uint8_t []){0x85}, 1, 0},
    {0xB8, (uint8_t []){0x20}, 1, 0},
    {0xC1, (uint8_t []){0x78}, 1, 0},
    {0xC2, (uint8_t []){0x78}, 1, 0},
    {0xD0, (uint8_t []){0x88}, 1, 0},
    {0xE0, (uint8_t []){0x00, 0x00, 0x02}, 3, 0},
    {0xE1, (uint8_t []){0x06, 0xa0, 0x08, 0xa0, 0x05, 0xa0, 0x07, 0xa0, 0x00, 0x44, 0x44}, 11, 0},
    {0xE2, (uint8_t []){0x20, 0x20, 0x44, 0x44, 0x96, 0xa0, 0x00, 0x00, 0x96, 0xa0, 0x00, 0x00}, 12, 0},
    {0xE3, (uint8_t []){0x00, 0x00, 0x22, 0x22}, 4, 0},
    {0xE4, (uint8_t []){0x44, 0x44}, 2, 0},
    {0xE5, (uint8_t []){0x0d, 0x91, 0xa0, 0xa0, 0x0f, 0x93, 0xa0, 0xa0, 0x09, 0x8d, 0xa0, 0xa0, 0x0b, 0x8f, 0xa0, 0xa0}, 16, 0},
    {0xE6, (uint8_t []){0x00, 0x00, 0x22, 0x22}, 4, 0},
    {0xE7, (uint8_t []){0x44, 0x44}, 2, 0},
    {0xE8, (uint8_t []){0x0c, 0x90, 0xa0, 0xa0, 0x0e, 0x92, 0xa0, 0xa0, 0x08, 0x8c, 0xa0, 0xa0, 0x0a, 0x8e, 0xa0, 0xa0}, 16, 0},
    {0xE9, (uint8_t []){0x36, 0x00}, 2, 0},
    {0xEB, (uint8_t []){0x00, 0x01, 0xe4, 0xe4, 0x44, 0x88, 0x40}, 7, 0},
    {0xED, (uint8_t []){0xff, 0x45, 0x67, 0xfa, 0x01, 0x2b, 0xcf, 0xff, 0xff, 0xfc, 0xb2, 0x10, 0xaf, 0x76, 0x54, 0xff}, 16, 0},
    {0xEF, (uint8_t []){0x10, 0x0d, 0x04, 0x08, 0x3f, 0x1f}, 6, 0},
    {0xFF, (uint8_t []){0x77, 0x01, 0x00, 0x00, 0x00}, 5, 0},
};

/* ----------------------------------------------------- LVGL panel callbacks */

static void lvgl_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map)
{
    esp_lcd_panel_handle_t panel = (esp_lcd_panel_handle_t)lv_display_get_user_data(disp);
    esp_lcd_panel_draw_bitmap(panel, area->x1, area->y1, area->x2 + 1, area->y2 + 1, px_map);
}

static bool notify_lvgl_flush_ready(esp_lcd_panel_handle_t panel,
                                    esp_lcd_dpi_panel_event_data_t *edata,
                                    void *user_ctx)
{
    (void)panel;
    (void)edata;
    lv_display_flush_ready((lv_display_t *)user_ctx);
    return false;
}

static void lvgl_tick_cb(void *arg)
{
    (void)arg;
    lv_tick_inc(P4_LVGL_TICK_MS);
}

/* ---------------------------------------------------- chat bubble helpers */

static void style_bubble(lv_obj_t *obj, bool self)
{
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

static int16_t estimate_height(const char *text, int16_t width, int16_t line_h)
{
    const int16_t chars_per_line = (width - 24) / 7;
    if (chars_per_line <= 0) {
        return (int16_t)(line_h + 20);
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
        if (lines >= 6) {
            break;
        }
    }
    if (lines == 0) {
        lines = 1;
    }
    return (int16_t)(lines * line_h + 24);
}

static void relayout_bubbles_locked(void)
{
    if (!s_ui_ready || objects.chat_list == NULL) {
        return;
    }
    lv_obj_update_layout(objects.chat_list);
    int32_t list_h = lv_obj_get_content_height(objects.chat_list);

    int first_visible = 0;
    int32_t sum = LIST_PAD;
    for (int i = s_bubble_count - 1; i >= 0; i--) {
        sum += s_bubbles[i].height + BUBBLE_GAP;
        if (sum > list_h) {
            first_visible = i + 1;
            break;
        }
    }
    if (first_visible > s_bubble_count - 1) first_visible = s_bubble_count - 1;
    if (first_visible < 0) first_visible = 0;

    int32_t cursor = LIST_PAD;
    for (int i = 0; i < s_bubble_count; i++) {
        ui_bubble_t *b = &s_bubbles[i];
        if (!b->used) continue;
        if (i < first_visible) {
            lv_obj_add_flag(b->obj, LV_OBJ_FLAG_HIDDEN);
            continue;
        }
        lv_obj_clear_flag(b->obj, LV_OBJ_FLAG_HIDDEN);
        lv_obj_set_pos(b->obj, b->self ? (P4_LCD_H_RES - 16 - BUBBLE_W_SELF) : 16, cursor);
        cursor += b->height + BUBBLE_GAP;
    }

    if (cursor < list_h) {
        int32_t shift = list_h - cursor;
        for (int i = 0; i < s_bubble_count; i++) {
            ui_bubble_t *b = &s_bubbles[i];
            if (!b->used || lv_obj_has_flag(b->obj, LV_OBJ_FLAG_HIDDEN)) continue;
            lv_obj_set_y(b->obj, lv_obj_get_y(b->obj) + shift);
        }
    }
}

static void add_bubble_locked(const char *text, bool self)
{
    if (!s_ui_ready || objects.chat_list == NULL || text == NULL || text[0] == '\0') {
        return;
    }
    if (s_bubble_count >= BUBBLE_MAX) {
        if (s_bubbles[0].used) {
            lv_obj_delete(s_bubbles[0].obj);
        }
        memmove(&s_bubbles[0], &s_bubbles[1], sizeof(ui_bubble_t) * (BUBBLE_MAX - 1));
        memset(&s_bubbles[BUBBLE_MAX - 1], 0, sizeof(ui_bubble_t));
        s_bubble_count = BUBBLE_MAX - 1;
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

    ui_bubble_t *b = &s_bubbles[s_bubble_count++];
    b->used = true;
    b->self = self;
    b->height = height;
    b->obj = obj;

    lv_obj_scroll_to_y(objects.chat_list, LV_COORD_MAX, LV_ANIM_OFF);
    relayout_bubbles_locked();
}

static void sync_ctx_locked(const p4_ctx_t *ctx, bool s3_online)
{
    if (!s_ui_ready || ctx == NULL) {
        return;
    }

    bool occ_map[P4_LINK_SLOT_COUNT] = {false};
    for (int i = 0; i < ctx->occupied_count && i < P4_LINK_SLOT_COUNT; i++) {
        uint8_t slot_no = ctx->occupied[i];
        if (slot_no >= 1 && slot_no <= P4_LINK_SLOT_COUNT) {
            occ_map[slot_no - 1] = true;
        }
    }

    lv_obj_t *cells[P4_LINK_SLOT_COUNT] = {
        objects.slot_1, objects.slot_2, objects.slot_3, objects.slot_4, objects.slot_5,
        objects.slot_6, objects.slot_7, objects.slot_8, objects.slot_9, objects.slot_10,
    };
    for (int i = 0; i < P4_LINK_SLOT_COUNT; i++) {
        if (cells[i] == NULL) continue;
        bool busy = ctx->valid ? occ_map[i] : false;
        lv_obj_set_style_bg_color(cells[i], lv_color_hex(busy ? 0xfef2f2 : 0xecfdf5), LV_PART_MAIN);
        lv_obj_set_style_border_color(cells[i], lv_color_hex(busy ? 0xef4444 : 0x10b981), LV_PART_MAIN);
        lv_obj_t *st_lbl = lv_obj_get_child(cells[i], 1);
        if (st_lbl != NULL) {
            lv_label_set_text(st_lbl, busy ? "co xe" : "trong");
            lv_obj_set_style_text_color(st_lbl, lv_color_hex(busy ? 0x991b1b : 0x065f46), LV_PART_MAIN);
        }
    }

    char buf[64];
    int free_cnt = ctx->valid ? ctx->free_count : P4_LINK_SLOT_COUNT;
    int busy_cnt = P4_LINK_SLOT_COUNT - free_cnt;
    if (busy_cnt < 0) busy_cnt = 0;
    if (busy_cnt > P4_LINK_SLOT_COUNT) busy_cnt = P4_LINK_SLOT_COUNT;

    if (objects.slots_sub != NULL) {
        if (ctx->valid) {
            lv_snprintf(buf, sizeof(buf), "Cho trong: %d/%d | Cong: %s",
                        free_cnt, P4_LINK_SLOT_COUNT, ctx->gate_open ? "MO" : "DONG");
        } else {
            lv_snprintf(buf, sizeof(buf), "Cho du lieu tu S3...");
        }
        lv_label_set_text(objects.slots_sub, buf);
    }
    if (objects.slots_bar != NULL) {
        lv_bar_set_value(objects.slots_bar, busy_cnt, LV_ANIM_OFF);
    }
    if (objects.recent_1 != NULL) {
        if (ctx->valid && ctx->recent_plate[0] != '\0') {
            lv_snprintf(buf, sizeof(buf), "Xe gan nhat: %s", ctx->recent_plate);
            lv_label_set_text(objects.recent_1, buf);
        } else {
            lv_label_set_text(objects.recent_1, "--");
        }
    }
    if (objects.set_uart != NULL) {
        lv_label_set_text(objects.set_uart, s3_online ? "115200 (S3 OK)" : "115200 (cho S3)");
    }
}

/* ----------------------------------------------------------- LVGL port task */

static void lvgl_port_task(void *arg)
{
    (void)arg;
    unsigned last_rx = (unsigned)-1;
    uint32_t ticks = 0;

    for (;;) {
        _lock_acquire(&s_lvgl_lock);
        uint32_t delay_ms = lv_timer_handler();
        ui_tick();
        if ((ticks++ % 25U) == 0U) {
            unsigned rx = port_link_s3_rx_frames();
            if (rx != last_rx) {
                p4_ctx_t ctx;
                port_link_s3_ctx(&ctx);
                sync_ctx_locked(&ctx, port_link_s3_online());
                last_rx = rx;
            }
        }
        _lock_release(&s_lvgl_lock);

        if (delay_ms < 10) delay_ms = 10;
        if (delay_ms > 50) delay_ms = 50;
        vTaskDelay(pdMS_TO_TICKS(delay_ms));
    }
}

/* --------------------------------------------------------------- public API */

bool p4_ui_init(void)
{
    if (s_ui_ready) {
        return true;
    }

    esp_ldo_channel_handle_t ldo_mipi_phy = NULL;
    esp_ldo_channel_config_t ldo_cfg = {
        .chan_id = P4_MIPI_LDO_CHAN,
        .voltage_mv = P4_MIPI_LDO_MV,
    };
    if (esp_ldo_acquire_channel(&ldo_cfg, &ldo_mipi_phy) != ESP_OK) {
        ESP_LOGE(TAG, "LDO3 init failed");
        return false;
    }

    esp_lcd_dsi_bus_handle_t dsi_bus = NULL;
    esp_lcd_dsi_bus_config_t bus_cfg = {
        .bus_id = 0,
        .num_data_lanes = P4_LCD_LANE_NUM,
        .phy_clk_src = MIPI_DSI_PHY_CLK_SRC_DEFAULT,
        .lane_bit_rate_mbps = P4_LCD_LANE_BITRATE_MBPS,
    };
    if (esp_lcd_new_dsi_bus(&bus_cfg, &dsi_bus) != ESP_OK) {
        ESP_LOGE(TAG, "DSI bus init failed");
        return false;
    }

    esp_lcd_panel_io_handle_t dbi_io = NULL;
    esp_lcd_dbi_io_config_t dbi_cfg = {
        .virtual_channel = 0,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    if (esp_lcd_new_panel_io_dbi(dsi_bus, &dbi_cfg, &dbi_io) != ESP_OK) {
        ESP_LOGE(TAG, "DBI IO init failed");
        return false;
    }

    esp_lcd_dpi_panel_config_t dpi_cfg = {
        .virtual_channel = 0,
        .dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
        .dpi_clock_freq_mhz = P4_LCD_DPI_CLK_MHZ,
        .pixel_format = LCD_COLOR_PIXEL_FORMAT_RGB888,
        .in_color_format = LCD_COLOR_FMT_RGB888,
        .out_color_format = LCD_COLOR_FMT_RGB888,
        .video_timing = {
            .h_size = P4_LCD_H_RES,
            .v_size = P4_LCD_V_RES,
            .hsync_back_porch = P4_LCD_HBP,
            .hsync_pulse_width = P4_LCD_HSYNC,
            .hsync_front_porch = P4_LCD_HFP,
            .vsync_back_porch = P4_LCD_VBP,
            .vsync_pulse_width = P4_LCD_VSYNC,
            .vsync_front_porch = P4_LCD_VFP,
        },
        .flags.use_dma2d = true,
    };

    st7701_vendor_config_t vendor_cfg = {
        .mipi_config = {
            .dsi_bus = dsi_bus,
            .dpi_config = &dpi_cfg,
        },
        .flags.use_mipi_interface = 1,
        .init_cmds = s_st7701_cmds,
        .init_cmds_size = sizeof(s_st7701_cmds) / sizeof(s_st7701_cmds[0]),
    };

    esp_lcd_panel_dev_config_t dev_cfg = {
        .reset_gpio_num = -1,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 24,
        .vendor_config = &vendor_cfg,
    };

    esp_lcd_panel_handle_t panel = NULL;
    if (esp_lcd_new_panel_st7701(dbi_io, &dev_cfg, &panel) != ESP_OK) {
        ESP_LOGE(TAG, "ST7701 panel create failed");
        return false;
    }
    ESP_ERROR_CHECK(esp_lcd_panel_reset(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_init(panel));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_sleep(panel, false));
    ESP_ERROR_CHECK(esp_lcd_panel_disp_on_off(panel, true));

    lv_init();
    lv_display_t *disp = lv_display_create(P4_LCD_H_RES, P4_LCD_V_RES);
    lv_display_set_user_data(disp, panel);
    lv_display_set_color_format(disp, LV_COLOR_FORMAT_RGB888);

    size_t buf_sz = P4_LCD_H_RES * P4_LVGL_DRAW_LINES * sizeof(lv_color_t);
    void *buf1 = heap_caps_malloc(buf_sz, MALLOC_CAP_SPIRAM);
    void *buf2 = heap_caps_malloc(buf_sz, MALLOC_CAP_SPIRAM);
    if (!buf1 || !buf2) {
        ESP_LOGE(TAG, "LVGL draw buffer alloc failed (%u B)", (unsigned)buf_sz);
        return false;
    }
    lv_display_set_buffers(disp, buf1, buf2, buf_sz, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(disp, lvgl_flush_cb);

    esp_lcd_dpi_panel_event_callbacks_t cbs = {
        .on_color_trans_done = notify_lvgl_flush_ready,
    };
    ESP_ERROR_CHECK(esp_lcd_dpi_panel_register_event_callbacks(panel, &cbs, disp));

    esp_timer_handle_t tick_timer = NULL;
    const esp_timer_create_args_t tick_args = {
        .callback = &lvgl_tick_cb,
        .name = "lvgl_tick",
    };
    ESP_ERROR_CHECK(esp_timer_create(&tick_args, &tick_timer));
    ESP_ERROR_CHECK(esp_timer_start_periodic(tick_timer, P4_LVGL_TICK_MS * 1000));

    _lock_acquire(&s_lvgl_lock);
    memset(s_bubbles, 0, sizeof(s_bubbles));
    s_bubble_count = 0;
    ui_init();
    s_ui_ready = true;
    if (objects.chat_list != NULL) {
        lv_obj_clean(objects.chat_list);
    }
    if (objects.chat_sub != NULL) {
        lv_label_set_text(objects.chat_sub, "Dang khoi dong Needle2 AI...");
    }
    add_bubble_locked("Dang nap mo hinh AI Needle2 (13.7 MB)...", false);
    _lock_release(&s_lvgl_lock);

    xTaskCreate(lvgl_port_task, "lvgl_ui", P4_LVGL_STACK_SIZE, NULL, P4_LVGL_TASK_PRIO, NULL);
    ESP_LOGI(TAG, "Light Theme UI san sang (%dx%d, draw_buf=%u B x2)", P4_LCD_H_RES, P4_LCD_V_RES, (unsigned)buf_sz);
    return true;
}

void p4_ui_set_status(const char *status)
{
    if (!s_ui_ready || status == NULL) return;
    _lock_acquire(&s_lvgl_lock);
    if (objects.chat_sub != NULL) {
        lv_label_set_text(objects.chat_sub, status);
    }
    _lock_release(&s_lvgl_lock);
}

void p4_ui_add_user_msg(const char *text)
{
    if (!s_ui_ready || text == NULL) return;
    _lock_acquire(&s_lvgl_lock);
    add_bubble_locked(text, true);
    _lock_release(&s_lvgl_lock);
}

void p4_ui_add_bot_msg(const char *text)
{
    if (!s_ui_ready || text == NULL) return;
    _lock_acquire(&s_lvgl_lock);
    add_bubble_locked(text, false);
    _lock_release(&s_lvgl_lock);
}

void p4_ui_sync_ctx(const p4_ctx_t *ctx, bool s3_online)
{
    if (!s_ui_ready || ctx == NULL) return;
    _lock_acquire(&s_lvgl_lock);
    sync_ctx_locked(ctx, s3_online);
    _lock_release(&s_lvgl_lock);
}

void p4_ui_show_screen(int screen_id)
{
    if (!s_ui_ready) return;
    if (screen_id < _SCREEN_ID_FIRST || screen_id > _SCREEN_ID_LAST) return;
    _lock_acquire(&s_lvgl_lock);
    loadScreen((enum ScreensEnum)screen_id);
    _lock_release(&s_lvgl_lock);
}
