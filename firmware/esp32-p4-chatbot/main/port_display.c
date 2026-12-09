/**
 * @file port_display.c
 * @brief MIPI-DSI + LVGL cho panel JD9365 10.1" 800x1280 trên ESP32-P4.
 *
 * Toàn bộ thông số dưới đây lấy từ driver hãng đi kèm board, không phải suy đoán:
 *   `D:\Esp32\JC-ESP32P4-M3-DEV\1-Demo\ARDUINO-DEMO\jc_esp32p4_m3_lvgl_v8\`
 *     - `src/lcd/esp_lcd_jd9365_10_1.h` -> macro bus/DPI
 *     - `src/lcd/esp_lcd_jd9365_10_1.c` -> bảng lệnh init của nhà sản xuất
 *     - `pins_config.h`                 -> LCD_RST -1 (reset mềm), H_RES/V_RES
 *
 * ĐÍNH CHÍNH 2026-12-09 — vì sao màn hình trước đó không lên hình:
 *   Firmware cũ cấu hình ST7701S 480x640 RGB888, 1 lane 500 Mbps, DPI 16 MHz.
 *   Board này gắn panel JD9365 800x1280 RGB565 cần 2 lane 1500 Mbps, DPI 80 MHz.
 *   Sai cả 4 thông số (driver, độ phân giải, số lane, định dạng màu) nên không
 *   có tín hiệu nào khớp. Toàn bộ tài liệu hãng không nhắc ST7701 lần nào.
 *
 * Backlight: panel này điều khiển độ sáng qua I2C (0x45, thanh ghi 0x96) chứ
 * không phải GPIO. Không bật backlight thì panel vẫn "chạy" nhưng đen thui —
 * đây là lý do thứ hai khiến màn hình trông như không hoạt động.
 */

#include "port_display.h"

#include <string.h>

#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_check.h"
#include "esp_err.h"
#include "esp_heap_caps.h"
#include "esp_lcd_jd9365_10_1.h"
#include "esp_lcd_mipi_dsi.h"
#include "esp_lcd_panel_ops.h"
#include "esp_ldo_regulator.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

static const char *TAG = "p4_display";

/**
 * Thoát sớm khi một bước khởi tạo thất bại.
 * Dùng macro riêng thay vì `ESP_RETURN_ON_ERROR` để không phải lặp lại TAG +
 * format ở mỗi lời gọi.
 */
#define LCD_CHECK(expr)                                                       \
    do {                                                                      \
        esp_err_t err_ = (expr);                                              \
        if (err_ != ESP_OK) {                                                 \
            ESP_LOGE(TAG, "%s that bai: %s", #expr, esp_err_to_name(err_));    \
            return false;                                                     \
        }                                                                     \
    } while (0)

/* --- Thông số tấm nền (JD9365 10.1", 800x1280) --------------------------- */

/* JD9365_PANEL_BUS_DSI_2CH_CONFIG(): 2 lane, 1500 Mbps/lane. */
#define LCD_LANE_NUM 2
#define LCD_LANE_BITRATE_MBPS 1500

/* JD9365_800_1280_PANEL_60HZ_DPI_CONFIG(): DPI 80 MHz. */
#define LCD_DPI_CLK_MHZ 80

/*
 * Video timing PHẢI khớp đúng bản chạy được của hãng
 * (`xiaozhi-esp32/main/boards/guition-jc-esp32p4-m3-dev/esp32p4-m3-dev.cc`):
 *   hsync_pulse_width=20, hsync_back_porch=20, hsync_front_porch=40
 *   vsync_pulse_width=10, vsync_back_porch=4,  vsync_front_porch=30
 *
 * LƯU Ý: macro `JD9365_800_1280_PANEL_60HZ_DPI_CONFIG()` trong driver hãng
 * Arduino lại ghi vsync_pulse_width=4, vsync_back_porch=10 — NGƯỢC với bản
 * chạy được của xiaozhi. Bản xiaozhi là bản đã chạy thật trên board này; lấy
 * theo nó. Đảo hai số này làm panel không bắt được VSYNC.
 */
#define LCD_HSYNC 20
#define LCD_HBP 20
#define LCD_HFP 40
#define LCD_VSYNC 10
#define LCD_VBP 4
#define LCD_VFP 30

/* LDO chân 3 = VDD_MIPI_DPHY, bắt buộc 2.5 V trước khi dùng DSI. */
#define LCD_PHY_LDO_CHAN 3
#define LCD_PHY_LDO_MV 2500

/*
 * Backlight qua I2C: chip đèn nền ở địa chỉ 7-bit 0x45, thanh ghi 0x96.
 * Panel 10.1" (101M / 10.1-DSI-TOUCH-A) dùng 0x96; bản biến thể dùng 0x86.
 * Bus I2C này là I2C_NUM_1 — cùng bus với ES8311 nhưng khác thiết bị.
 */
#define LCD_BL_I2C_PORT I2C_NUM_1
#define LCD_BL_I2C_SDA 7
#define LCD_BL_I2C_SCL 8
#define LCD_BL_I2C_ADDR 0x45
#define LCD_BL_REG 0x96
#define LCD_BL_LEVEL_ON 100

/* --- Trạng thái --------------------------------------------------------- */

static lv_display_t *s_display;
static esp_lcd_panel_handle_t s_panel;
static SemaphoreHandle_t s_lvgl_mutex;
static esp_timer_handle_t s_tick_timer;
static i2c_master_bus_handle_t s_i2c_bus;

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
        /*
         * Sàn 20 ms, không phải 2 ms: task này chạy cùng core với task IDLE và
         * task watchdog. Delay quá ngắn làm IDLE0 không được chạy đủ lâu, và
         * watchdog bắn "IDLE0 did not reset" — đúng như log 2026-12-09 13:31.
         * 20 ms vẫn cho UI ~50 nhịp/giây, thừa cho một màn hình tĩnh như bảng
         * trạng thái + khung chat.
         */
        if (wait_ms < 20) {
            wait_ms = 20;
        }
        if (wait_ms > 500) {
            wait_ms = 500;
        }
        vTaskDelay(pdMS_TO_TICKS(wait_ms));
    }
}

/* --- Khởi tạo ----------------------------------------------------------- */

static bool phy_power_on(void) {
    esp_ldo_channel_handle_t ldo = NULL;
    const esp_ldo_channel_config_t cfg = {
        .chan_id = LCD_PHY_LDO_CHAN,
        .voltage_mv = LCD_PHY_LDO_MV,
    };
    /* LDO giữ nguyên suốt đời, không giải phóng handle là chủ đích. */
    esp_err_t err = esp_ldo_acquire_channel(&cfg, &ldo);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "cap nguon MIPI PHY that bai (%s)", esp_err_to_name(err));
        return false;
    }
    ESP_LOGI(TAG, "MIPI PHY da co nguon (LDO%d @ %d mV)", LCD_PHY_LDO_CHAN, LCD_PHY_LDO_MV);
    return true;
}

/**
 * Tạo bus I2C1 dùng chung cho chip đèn nền (0x45).
 *
 * BẮT BUỘC gọi trước `esp_lcd_new_panel_jd9365`: driver hãng tự bật đèn nền
 * bên trong hàm đó bằng `i2c_master_get_bus_handle(1, ...)`, tức nó *lấy* bus
 * đã tồn tại chứ không tự tạo. Thiếu bus thì handle là NULL và mọi lệnh I2C
 * sau đó trả `ESP_ERR_INVALID_STATE` — log 2026-12-09 13:31 đúng hiện tượng này.
 *
 * Không tự gửi lệnh bật đèn ở đây: driver đã gửi (0x95/0x96 với 0x11, 0x17,
 * 0x00, 0xFF). Gửi trùng chỉ làm panel nhận hai chuỗi lệnh chồng nhau.
 */
static bool i2c_bus_init(void) {
    if (s_i2c_bus != NULL) {
        return true;
    }
    const i2c_master_bus_config_t bus_cfg = {
        .i2c_port = LCD_BL_I2C_PORT,
        .sda_io_num = LCD_BL_I2C_SDA,
        .scl_io_num = LCD_BL_I2C_SCL,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .flags.enable_internal_pullup = 1,
    };
    esp_err_t err = i2c_new_master_bus(&bus_cfg, &s_i2c_bus);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "khong tao duoc bus I2C%d cho den nen (%s)", (int)LCD_BL_I2C_PORT,
                 esp_err_to_name(err));
        s_i2c_bus = NULL;
        return false;
    }
    ESP_LOGI(TAG, "buoc 0/5: bus I2C%d san sang (SDA=%d SCL=%d)", (int)LCD_BL_I2C_PORT,
             LCD_BL_I2C_SDA, LCD_BL_I2C_SCL);
    return true;
}

/**
 * Quét bus I2C1 để biết chip nào thật sự đáp lời.
 *
 * Vì sao cần: nếu chip đèn nền không trả lời ở 0x45 thì màn hình sẽ tối dù DSI
 * hoàn toàn đúng — và không có cách nào phân biệt "sai địa chỉ", "sai chân bus"
 * hay "panel không có điện" nếu không quét. Log này là bằng chứng, không phải
 * chẩn đoán suy đoán.
 *
 * Các địa chỉ đáng chú ý:
 *   0x18  ES8311 audio codec
 *   0x45  chip đèn nền 101M / 10.1-DSI-TOUCH-A
 *   0x5D  GT911 touch (địa chỉ thay thế: 0x14)
 */
static void i2c_scan_bus(void) {
    if (s_i2c_bus == NULL) {
        return;
    }
    int found = 0;
    for (uint8_t addr = 0x08; addr < 0x78; addr++) {
        /* probe: chỉ cần biết có ACK hay không, không đọc dữ liệu. */
        if (i2c_master_probe(s_i2c_bus, addr, 50) == ESP_OK) {
            const char *name = "";
            if (addr == 0x18) {
                name = " (ES8311 audio)";
            } else if (addr == 0x45) {
                name = " (den nen)";
            } else if (addr == 0x5D || addr == 0x14) {
                name = " (GT911 touch)";
            }
            ESP_LOGI(TAG, "I2C1 thay thiet bi 0x%02X%s", addr, name);
            found++;
        }
    }
    if (found == 0) {
        ESP_LOGE(TAG, "I2C1 KHONG thay thiet bi nao — kiem tra chan SDA=%d SCL=%d va nguon panel",
                 LCD_BL_I2C_SDA, LCD_BL_I2C_SCL);
    } else {
        ESP_LOGI(TAG, "I2C1: %d thiet bi", found);
    }
}

bool p4_display_init(void) {
    if (s_display != NULL) {
        return true;
    }

    if (!phy_power_on()) {
        return false;
    }

    /*
     * 0. Bus I2C1 PHẢI có trước khi tạo panel.
     *
     * Driver JD9365 (bản hãng) tự bật đèn nền ngay trong `esp_lcd_new_panel_jd9365`
     * bằng `i2c_master_get_bus_handle(1, ...)` — nó lấy bus đã tồn tại, không tự
     * tạo. Nếu bus chưa có thì handle trả NULL và mọi lệnh I2C sau đó thất bại
     * (`this port has not been initialized`), đèn nền không bao giờ sáng.
     */
    if (!i2c_bus_init()) {
        ESP_LOGE(TAG, "khong co bus I2C1; den nen se khong bat duoc");
    } else {
        i2c_scan_bus();
    }

    /* 1. DSI bus: 2 lane, 1500 Mbps — sai số lane là màn hình trắng. */
    esp_lcd_dsi_bus_handle_t dsi_bus = NULL;
    const esp_lcd_dsi_bus_config_t bus_cfg = {
        .bus_id = 0,
        .num_data_lanes = LCD_LANE_NUM,
        .phy_clk_src = MIPI_DSI_PHY_CLK_SRC_DEFAULT,
        .lane_bit_rate_mbps = LCD_LANE_BITRATE_MBPS,
    };
    LCD_CHECK(esp_lcd_new_dsi_bus(&bus_cfg, &dsi_bus));

    /* 2. DBI IO: gửi lệnh khởi tạo qua kênh điều khiển. */
    esp_lcd_panel_io_handle_t dbi_io = NULL;
    const esp_lcd_dbi_io_config_t dbi_cfg = {
        .virtual_channel = 0,
        .lcd_cmd_bits = 8,
        .lcd_param_bits = 8,
    };
    LCD_CHECK(esp_lcd_new_panel_io_dbi(dsi_bus, &dbi_cfg, &dbi_io));

    /* 3. DPI panel: 800x1280 RGB565 @ 80 MHz (JD9365_800_1280_..._60HZ). */
    esp_lcd_dpi_panel_config_t dpi_cfg = {
        .virtual_channel = 0,
        .dpi_clk_src = MIPI_DSI_DPI_CLK_SRC_DEFAULT,
        .dpi_clock_freq_mhz = LCD_DPI_CLK_MHZ,
        .pixel_format = LCD_COLOR_PIXEL_FORMAT_RGB565,
        .in_color_format = LCD_COLOR_FMT_RGB565,
        .out_color_format = LCD_COLOR_FMT_RGB565,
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

    jd9365_vendor_config_t vendor_cfg = {
        .mipi_config =
            {
                .dsi_bus = dsi_bus,
                .dpi_config = &dpi_cfg,
                .lane_num = LCD_LANE_NUM,
            },
        .flags =
            {
                /* Bắt buộc: không có cờ này component sẽ dùng đường RGB. */
                .use_mipi_interface = 1,
            },
        /* NULL = dùng bảng lệnh init của nhà sản xuất trong driver. */
        .init_cmds = NULL,
        .init_cmds_size = 0,
    };

    const esp_lcd_panel_dev_config_t panel_cfg = {
        /* Hãng để LCD_RST = -1: reset đi qua đường mềm (SWRESET). */
        .reset_gpio_num = -1,
        .rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB,
        /* RGB565 = 16 bit. */
        .bits_per_pixel = 16,
        .vendor_config = &vendor_cfg,
    };

    LCD_CHECK(esp_lcd_new_panel_jd9365(dbi_io, &panel_cfg, &s_panel));
    LCD_CHECK(esp_lcd_panel_reset(s_panel));
    LCD_CHECK(esp_lcd_panel_init(s_panel));

    /*
     * 4. Đèn nền: driver hãng đã bật trong `esp_lcd_new_panel_jd9365` ở bước 3
     * (gửi 0x95/0x96 qua I2C1). Không gửi lại — hai chuỗi lệnh chồng nhau làm
     * độ sáng không xác định.
     */
    ESP_LOGI(TAG, "buoc 4/5: den nen do driver JD9365 bat (I2C1 @ 0x%02X)", LCD_BL_I2C_ADDR);

    /* 5. LVGL. */
    lv_init();

    s_display = lv_display_create(P4_LCD_H_RES, P4_LCD_V_RES);
    if (s_display == NULL) {
        ESP_LOGE(TAG, "lv_display_create that bai");
        return false;
    }
    lv_display_set_user_data(s_display, s_panel);
    lv_display_set_color_format(s_display, LV_COLOR_FORMAT_RGB565);

    /* Draw buffer 1/10 màn hình, 2 buffer trong PSRAM: 800*128*2 = 204 KB mỗi cái. */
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

    /* 6. Tick 2 ms + task LVGL. */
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

    /* Task LVGL CHƯA chạy: xem `p4_display_start()`. UI phải dựng xong trước. */
    ESP_LOGI(TAG, "buoc 5/5: man hinh san sang: %dx%d RGB565, %d lane @ %d Mbps, DPI %d MHz",
             P4_LCD_H_RES, P4_LCD_V_RES, LCD_LANE_NUM, LCD_LANE_BITRATE_MBPS, LCD_DPI_CLK_MHZ);
    return true;
}

void p4_display_start(void) {
    static bool s_started;
    if (s_started || s_display == NULL) {
        return;
    }
    if (xTaskCreate(lvgl_task, "lvgl", 6 * 1024, NULL, 2, NULL) != pdPASS) {
        ESP_LOGE(TAG, "khong tao duoc task LVGL");
        return;
    }
    s_started = true;
    ESP_LOGI(TAG, "task LVGL da chay");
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
