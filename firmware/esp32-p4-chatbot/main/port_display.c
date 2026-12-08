/**
 * @file port_display.c
 * @brief MIPI-DSI + LVGL cho tam nen 2.8" ST7701S 480x640 tren ESP32-P4.
 *
 * Nguon tham chieu da chay that: `D:\Esp32_Project\mipi_dsi` (cung board
 * JC-ESP32P4-M3-DEV, cung tam nen). Cac con so duoi day chep nguyen tu do,
 * khong phai gia dinh:
 *   DPI clock 16 MHz, H 4/20/10, V 4//bp14/fp8, 1 lane 500 Mbps, RGB888.
 *   Refresh = 16e6 / (4+20+10+480) / (4+14+8+640) = 73 Hz.
 *
 * Khong co PCA9536: V2 cua tam nen khong gan IC mo rong, backlight noi thang.
 */

#include "port_display.h"

#include <string.h>

#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_err.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_st7701.h"
#include "esp_ldo_regulator.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "esp_heap_caps.h"

static const char *TAG = "p4_display";

/**
 * Thoat som khi mot buoc khoi tao that bai.
 * Dung macro rieng thay vi `ESP_RETURN_ON_ERROR` de khong phai lap lai TAG +
 * format o moi loi goi.
 */
#define LCD_CHECK(expr)                                              \
    do {                                                             \
        esp_err_t err_ = (expr);                                     \
        if (err_ != ESP_OK) {                                         \
            ESP_LOGE(TAG, "%s that bai: %s", #expr, esp_err_to_name(err_)); \
            return false;                                            \
        }                                                            \
    } while (0)

/* --- Thong so tam nen (WLK2802MIPI-15P-V2) ------------------------------- */

#define LCD_DPI_CLK_MHZ 16
#define LCD_LANE_NUM 1
#define LCD_LANE_BITRATE_MBPS 500

#define LCD_HSYNC 4
#define LCD_HBP 20
#define LCD_HFP 10
#define LCD_VSYNC 4
#define LCD_VBP 14
#define LCD_VFP 8

/* LDO chan 3 = VDD_MIPI_DPHY, bat buoc 2.5 V truoc khi dung DSI. */
#define LCD_PHY_LDO_CHAN 3
#define LCD_PHY_LDO_MV 2500

/*
 * Bang lenh khoi tao ST7701S.
 *
 * Day KHONG phai bang lenh mac dinh cua component (mac dinh la 480x360 2 lane,
 * chep nguyen se khong len hinh). Bang nay lay tu project da chay that tren
 * dung tam nen nay, kem theo vendor config bang tay cua nha cung cap.
 */
static const st7701_lcd_init_cmd_t s_lcd_init_cmds[] = {
    /* Command2 BK3: mo khoa bank lenh */
    {0xFF, (uint8_t[]){0x77, 0x01, 0x00, 0x00, 0x13}, 5, 0},
    {0xEF, (uint8_t[]){0x08}, 1, 0},

    /* BK0: line / porch / frame rate */
    {0xFF, (uint8_t[]){0x77, 0x01, 0x00, 0x00, 0x10}, 5, 0},
    {0xC0, (uint8_t[]){0x4f, 0x00}, 2, 0},  /* so dong hien thi */
    {0xC1, (uint8_t[]){0x10, 0x0c}, 2, 0},  /* porch */
    {0xC2, (uint8_t[]){0x07, 0x14}, 2, 0},  /* dao dau + frame rate */
    {0xCC, (uint8_t[]){0x10}, 1, 0},
    /* Gamma duong / am */
    {0xB0, (uint8_t[]){0x0a, 0x18, 0x1e, 0x12, 0x16, 0x0c, 0x0e, 0x0d, 0x0c, 0x29, 0x06, 0x14, 0x13, 0x29,
                       0x33, 0x1c}, 16, 0},
    {0xB1, (uint8_t[]){0x0a, 0x19, 0x21, 0x0a, 0x0c, 0x00, 0x0c, 0x03, 0x03, 0x23, 0x01, 0x0e, 0x0c, 0x27,
                       0x2b, 0x1c}, 16, 0},

    /* BK1: dien ap / timing nguon */
    {0xFF, (uint8_t[]){0x77, 0x01, 0x00, 0x00, 0x11}, 5, 0},
    {0xB0, (uint8_t[]){0x5d}, 1, 0},  /* Vop */
    {0xB1, (uint8_t[]){0x61}, 1, 0},  /* VCOM */
    {0xB2, (uint8_t[]){0x84}, 1, 0},  /* VGH */
    {0xB3, (uint8_t[]){0x80}, 1, 0},
    {0xB5, (uint8_t[]){0x4d}, 1, 0},  /* VGL */
    {0xB7, (uint8_t[]){0x85}, 1, 0},
    {0xB8, (uint8_t[]){0x20}, 1, 0},
    {0xC1, (uint8_t[]){0x78}, 1, 0},
    {0xC2, (uint8_t[]){0x78}, 1, 0},
    {0xD0, (uint8_t[]){0x88}, 1, 0},  /* MIPI setting */

    /* GIP code */
    {0xE0, (uint8_t[]){0x00, 0x00, 0x02}, 3, 0},
    {0xE1, (uint8_t[]){0x06, 0xa0, 0x08, 0xa0, 0x05, 0xa0, 0x07, 0xa0, 0x00, 0x44, 0x44}, 11, 0},
    {0xE2, (uint8_t[]){0x20, 0x20, 0x44, 0x44, 0x96, 0xa0, 0x00, 0x00, 0x96, 0xa0, 0x00, 0x00}, 12, 0},
    {0xE3, (uint8_t[]){0x00, 0x00, 0x22, 0x22}, 4, 0},
    {0xE4, (uint8_t[]){0x44, 0x44}, 2, 0},
    {0xE5, (uint8_t[]){0x0d, 0x91, 0xa0, 0xa0, 0x0f, 0x93, 0xa0, 0xa0, 0x09, 0x8d, 0xa0, 0xa0, 0x0b, 0x8f,
                       0xa0, 0xa0}, 16, 0},
    {0xE6, (uint8_t[]){0x00, 0x00, 0x22, 0x22}, 4, 0},
    {0xE7, (uint8_t[]){0x44, 0x44}, 2, 0},
    {0xE8, (uint8_t[]){0x0c, 0x90, 0xa0, 0xa0, 0x0e, 0x92, 0xa0, 0xa0, 0x08, 0x8c, 0xa0, 0xa0, 0x0a, 0x8e,
                       0xa0, 0xa0}, 16, 0},
    {0xE9, (uint8_t[]){0x36, 0x00}, 2, 0},
    {0xEB, (uint8_t[]){0x00, 0x01, 0xe4, 0xe4, 0x44, 0x88, 0x40}, 7, 0},
    {0xED, (uint8_t[]){0xff, 0x45, 0x67, 0xfa, 0x01, 0x2b, 0xcf, 0xff, 0xff, 0xfc, 0xb2, 0x10, 0xaf, 0x76,
                       0x54, 0xff}, 16, 0},
    {0xEF, (uint8_t[]){0x10, 0x0d, 0x04, 0x08, 0x3f, 0x1f}, 6, 0},

    /* BK0: dong bank lenh */
    {0xFF, (uint8_t[]){0x77, 0x01, 0x00, 0x00, 0x00}, 5, 0},
};

/* --- Trang thai --------------------------------------------------------- */

static lv_display_t *s_display;
static esp_lcd_panel_handle_t s_panel;
static SemaphoreHandle_t s_lvgl_mutex;
static esp_timer_handle_t s_tick_timer;

/* --- Callback LVGL ------------------------------------------------------ */

static void lvgl_flush_cb(lv_display_t *disp, const lv_area_t *area, uint8_t *px_map) {
    esp_lcd_panel_handle_t panel = (esp_lcd_panel_handle_t)lv_display_get_user_data(disp);
    esp_lcd_panel_draw_bitmap(panel, area->x1, area->y1, area->x2 + 1, area->y2 + 1, px_map);
}

static bool on_color_trans_done(esp_lcd_panel_handle_t panel, esp_lcd_dpi_panel_event_data_t *edata,
                               void *user_ctx) {
    lv_display_flush_ready((lv_display_t *)user_ctx);
    return false;
}

static void lvgl_tick_cb(void *arg) { lv_tick_inc(2); }

static void lvgl_task(void *arg) {
    while (1) {
        uint32_t wait_ms;
        if (xSemaphoreTakeRecursive(s_lvgl_mutex, portMAX_DELAY) == pdTRUE) {
            wait_ms = lv_timer_handler();
            xSemaphoreGiveRecursive(s_lvgl_mutex);
        } else {
            wait_ms = 10;
        }
        /* San 2 ms de LVGL khong dot CPU; tran 500 ms de UI van thuc. */
        if (wait_ms < 2) {
            wait_ms = 2;
        }
        if (wait_ms > 500) {
            wait_ms = 500;
        }
        vTaskDelay(pdMS_TO_TICKS(wait_ms));
    }
}

/* --- Khoi tao ----------------------------------------------------------- */

static bool phy_power_on(void) {
    esp_ldo_channel_handle_t ldo = NULL;
    const esp_ldo_channel_config_t cfg = {
        .chan_id = LCD_PHY_LDO_CHAN,
        .voltage_mv = LCD_PHY_LDO_MV,
    };
    /* LDO giu nguyen suot doi, khong giai phong handle la chu dich. */
    esp_err_t err = esp_ldo_acquire_channel(&cfg, &ldo);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "cap nguon MIPI PHY that bai (%s)", esp_err_to_name(err));
        return false;
    }
    ESP_LOGI(TAG, "MIPI PHY da co nguon (LDO%d @ %d mV)", LCD_PHY_LDO_CHAN, LCD_PHY_LDO_MV);
    return true;
}

bool p4_display_init(void) {
    if (s_display != NULL) {
        return true;
    }

    if (!phy_power_on()) {
        return false;
    }

    /* 1. DSI bus: 1 lane, 500 Mbps. sai lane -> man trang. */
    esp_lcd_dsi_bus_handle_t dsi_bus = NULL;
    const esp_lcd_dsi_bus_config_t bus_cfg = {
        .bus_id = 0,
        .num_data_lanes = LCD_LANE_NUM,
        .phy_clk_src = MIPI_DSI_PHY_CLK_SRC_DEFAULT,
        .lane_bit_rate_mbps = LCD_LANE_BITRATE_MBPS,
    };
    LCD_CHECK(esp_lcd_new_dsi_bus(&bus_cfg, &dsi_bus));

    /* 2. DBI IO: gui lenh khoi tao qua kenh dieu khien. */
    esp_lcd_panel_io_handle_t dbi_io = NULL;
    const esp_lcd_dbi_io_config_t dbi_cfg = {
        .virtual_channel = 0,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    LCD_CHECK(esp_lcd_new_panel_io_dbi(dsi_bus, &dbi_cfg, &dbi_io));

    /* 3. DPI panel: 480x640 RGB888 @ 16 MHz. */
    esp_lcd_dpi_panel_config_t dpi_cfg = {
        .virtual_channel = 0,
        .dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
        .dpi_clock_freq_mhz = LCD_DPI_CLK_MHZ,
        .pixel_format = LCD_COLOR_PIXEL_FORMAT_RGB888,
        .in_color_format = LCD_COLOR_FMT_RGB888,
        .out_color_format = LCD_COLOR_FMT_RGB888,
        .num_fbs = 1,
        .video_timing = {
            .h_size = P4_LCD_H_RES,
            .v_size = P4_LCD_V_RES,
            .hsync_back_porch = LCD_HBP,
            .hsync_pulse_width = LCD_HSYNC,
            .hsync_front_porch = LCD_HFP,
            .vsync_back_porch = LCD_VBP,
            .vsync_pulse_width = LCD_VSYNC,
            .vsync_front_porch = LCD_VFP,
        },
        .flags.use_dma2d = true,
    };

    st7701_vendor_config_t vendor_cfg = {
        .mipi_config =
            {
                .dsi_bus = dsi_bus,
                .dpi_config = &dpi_cfg,
            },
        .flags =
            {
                /* Bat buoc: khong co co nay component se dung duong RGB. */
                .use_mipi_interface = 1,
            },
        .init_cmds = s_lcd_init_cmds,
        .init_cmds_size = sizeof(s_lcd_init_cmds) / sizeof(s_lcd_init_cmds[0]),
    };

    const esp_lcd_panel_dev_config_t panel_cfg = {
        /* V2 khong co PCA9536 nen reset di qua FFC, khong co GPIO rieng. */
        .reset_gpio_num = -1,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        .bits_per_pixel = 24,
        .vendor_config = &vendor_cfg,
    };

    LCD_CHECK(esp_lcd_new_panel_st7701(dbi_io, &panel_cfg, &s_panel));
    LCD_CHECK(esp_lcd_panel_reset(s_panel));
    LCD_CHECK(esp_lcd_panel_init(s_panel));
    /* ST7701 can ra khoi sleep truoc khi bat hien thi. */
    LCD_CHECK(esp_lcd_panel_disp_sleep(s_panel, false));
    LCD_CHECK(esp_lcd_panel_disp_on_off(s_panel, true));

    /* 4. LVGL. */
    lv_init();

    s_display = lv_display_create(P4_LCD_H_RES, P4_LCD_V_RES);
    if (s_display == NULL) {
        ESP_LOGE(TAG, "lv_display_create that bai");
        return false;
    }
    lv_display_set_user_data(s_display, s_panel);
    lv_display_set_color_format(s_display, LV_COLOR_FORMAT_RGB888);

    /* Draw buffer 1/10 man hinh, 2 buffer trong PSRAM: 480*64*3 = 92 KB moi cai. */
    const size_t buf_bytes = P4_LCD_H_RES * (P4_LCD_V_RES / 10) * sizeof(lv_color_t);
    void *buf1 = heap_caps_malloc(buf_bytes, MALLOC_CAP_SPIRAM);
    void *buf2 = heap_caps_malloc(buf_bytes, MALLOC_CAP_SPIRAM);
    if (buf1 == NULL || buf2 == NULL) {
        ESP_LOGE(TAG, "khong du PSRAM cho draw buffer (%u B x2)", (unsigned)buf_bytes);
        heap_caps_free(buf1);
        heap_caps_free(buf2);
        return false;
    }
    lv_display_set_buffers(s_display, buf1, buf2, buf_bytes, LV_DISPLAY_RENDER_MODE_PARTIAL);
    lv_display_set_flush_cb(s_display, lvgl_flush_cb);

    const esp_lcd_dpi_panel_event_callbacks_t cbs = {
        .on_color_trans_done = on_color_trans_done,
    };
    LCD_CHECK(esp_lcd_dpi_panel_register_event_callbacks(s_panel, &cbs, s_display));

    /* 5. Tick 2 ms + task LVGL. */
    const esp_timer_create_args_t tick_args = {
        .callback = lvgl_tick_cb,
        .name = "lvgl_tick",
    };
    LCD_CHECK(esp_timer_create(&tick_args, &s_tick_timer));
    LCD_CHECK(esp_timer_start_periodic(s_tick_timer, 2 * 1000));

    s_lvgl_mutex = xSemaphoreCreateRecursiveMutex();
    if (s_lvgl_mutex == NULL) {
        ESP_LOGE(TAG, "khong tao duoc mutex LVGL");
        return false;
    }
    if (xTaskCreate(lvgl_task, "lvgl", 6 * 1024, NULL, 2, NULL) != pdPASS) {
        ESP_LOGE(TAG, "khong tao duoc task LVGL");
        return false;
    }

    ESP_LOGI(TAG, "man hinh san sang: %dx%d, %d lane @ %d Mbps, DPI %d MHz", P4_LCD_H_RES,
             P4_LCD_V_RES, LCD_LANE_NUM, LCD_LANE_BITRATE_MBPS, LCD_DPI_CLK_MHZ);
    return true;
}

lv_display_t *p4_display_get(void) { return s_display; }

void p4_display_refresh_now(void) {
    if (s_lvgl_mutex == NULL) {
        return;
    }
    if (xSemaphoreTakeRecursive(s_lvgl_mutex, pdMS_TO_TICKS(50)) == pdTRUE) {
        (void)lv_timer_handler();
        xSemaphoreGiveRecursive(s_lvgl_mutex);
    }
}
