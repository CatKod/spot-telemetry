/**
 * @file cam_port_capture.c
 * @brief ESP32-CAM AI-Thinker + OV2640 qua component `espressif/esp32-camera`.
 *
 * Chan theo pinout chuan cua board AI-Thinker (xem docs/pinout-diagram.md
 * muc 2.3). Flash LED nam tren GPIO4 cua board.
 *
 * Dung JPEG QVGA: du cho bien so o khoang cach ~40-50 cm (HC-SR04 bao 45 cm),
 * va nho den muc khung tin khong lam tran UART 115200.
 */

#include "cam_port_capture.h"

#include "driver/gpio.h"
#include "esp_camera.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "cam_capture";

/* ---- Chan camera AI-Thinker -------------------------------------------- */
#define CAM_PIN_PWDN 32
#define CAM_PIN_RESET (-1)
#define CAM_PIN_XCLK 0
#define CAM_PIN_SIOD 26
#define CAM_PIN_SIOC 27

#define CAM_PIN_D7 35
#define CAM_PIN_D6 34
#define CAM_PIN_D5 39
#define CAM_PIN_D4 36
#define CAM_PIN_D3 21
#define CAM_PIN_D2 19
#define CAM_PIN_D1 18
#define CAM_PIN_D0 5
#define CAM_PIN_VSYNC 25
#define CAM_PIN_HREF 23
#define CAM_PIN_PCLK 22

/** Flash LED gan san tren board AI-Thinker. */
#define CAM_PIN_FLASH 4

/**
 * Handle mo: thuc chat la `camera_fb_t *`, nhung khong lo kieu do ra header
 * de main/OCR khong phai include `esp_camera.h`.
 */
struct cam_frame {
    void *fb; /**< camera_fb_t *; NULL nghia la khung da duoc tra. */
};

static bool s_ready;

/** Mot handle tai su dung: moi lan chi giu toi da mot khung. */
static struct cam_frame s_frame;

bool cam_port_capture_init(void) {
    camera_config_t cfg = {0};
    cfg.ledc_channel = LEDC_CHANNEL_0;
    cfg.ledc_timer = LEDC_TIMER_0;
    cfg.pin_d0 = CAM_PIN_D0;
    cfg.pin_d1 = CAM_PIN_D1;
    cfg.pin_d2 = CAM_PIN_D2;
    cfg.pin_d3 = CAM_PIN_D3;
    cfg.pin_d4 = CAM_PIN_D4;
    cfg.pin_d5 = CAM_PIN_D5;
    cfg.pin_d6 = CAM_PIN_D6;
    cfg.pin_d7 = CAM_PIN_D7;
    cfg.pin_xclk = CAM_PIN_XCLK;
    cfg.pin_pclk = CAM_PIN_PCLK;
    cfg.pin_vsync = CAM_PIN_VSYNC;
    cfg.pin_href = CAM_PIN_HREF;
    cfg.pin_sccb_sda = CAM_PIN_SIOD;
    cfg.pin_sccb_scl = CAM_PIN_SIOC;
    cfg.pin_pwdn = CAM_PIN_PWDN;
    cfg.pin_reset = CAM_PIN_RESET;
    cfg.xclk_freq_hz = 20000000;
    cfg.pixel_format = PIXFORMAT_JPEG;
    cfg.frame_size = FRAMESIZE_QVGA; /* 320x240 - du cho bien so */
    cfg.jpeg_quality = 12;
    cfg.fb_count = 2;
    /*
     * Board AI-Thinker ban pho thong KHONG co PSRAM; ban "ESP32-CAM + 8MB
     * PSRAM" thi co. Chon theo phan cung thuc te thay vi hard-code: JPEG QVGA
     * chi ~10-20 KB nen DRAM du, nhung FRAMESIZE_VGA thi can PSRAM.
     */
    const bool has_psram = heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0;
    cfg.fb_location = has_psram ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
    ESP_LOGI(TAG, "frame buffer: %s", has_psram ? "PSRAM" : "DRAM (khong co PSRAM)");
    cfg.grab_mode = CAMERA_GRAB_LATEST;

    esp_err_t err = esp_camera_init(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_camera_init that bai: %s", esp_err_to_name(err));
        return false;
    }

    sensor_t *sensor = esp_camera_sensor_get();
    if (sensor != NULL) {
        /* Anh bien so: khong lat, tuong phan hoi cao, khong giam sang tu dong. */
        sensor->set_vflip(sensor, 0);
        sensor->set_hmirror(sensor, 0);
        sensor->set_brightness(sensor, 0);
        sensor->set_contrast(sensor, 1);
        sensor->set_saturation(sensor, 0);
        sensor->set_gain_ctrl(sensor, 1);
        sensor->set_exposure_ctrl(sensor, 1);
        sensor->set_whitebal(sensor, 1);
        sensor->set_awb_gain(sensor, 1);
    }

    const gpio_config_t flash_cfg = {
        .pin_bit_mask = 1ULL << CAM_PIN_FLASH,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&flash_cfg);
    gpio_set_level(CAM_PIN_FLASH, 0);

    s_frame.fb = NULL;
    s_ready = true;
    ESP_LOGI(TAG, "camera san sang (QVGA JPEG)");
    return true;
}

static void flash_set(bool on) { gpio_set_level(CAM_PIN_FLASH, on ? 1 : 0); }

bool cam_port_capture_jpeg(bool flash, cam_frame_t **out) {
    if (out == NULL) {
        return false;
    }
    *out = NULL;
    if (!s_ready) {
        return false;
    }
    if (s_frame.fb != NULL) {
        /* Khung truoc chua tra - tra ho truoc khi chup khung moi. */
        ESP_LOGW(TAG, "khung truoc chua release, tra ho");
        esp_camera_fb_return((camera_fb_t *)s_frame.fb);
        s_frame.fb = NULL;
    }

    if (flash) {
        flash_set(true);
        /* OV2640 can ~120 ms on dinh phoi sang truoc khi chup. */
        vTaskDelay(pdMS_TO_TICKS(120));
    }

    /*
     * `CAMERA_GRAB_LATEST` da bo khung cu trong driver, nhung goi them mot
     * lan de chac chan khong lay anh tre tu lan trigger truoc.
     */
    camera_fb_t *stale = esp_camera_fb_get();
    if (stale != NULL) {
        esp_camera_fb_return(stale);
    }

    camera_fb_t *fb = esp_camera_fb_get();
    if (flash) {
        flash_set(false);
    }
    if (fb == NULL) {
        ESP_LOGW(TAG, "esp_camera_fb_get tra NULL");
        return false;
    }
    if (fb->format != PIXFORMAT_JPEG || fb->len == 0) {
        ESP_LOGW(TAG, "khung khong phai JPEG hoac rong");
        esp_camera_fb_return(fb);
        return false;
    }

    s_frame.fb = fb;
    *out = &s_frame;
    return true;
}

const uint8_t *cam_frame_data(const cam_frame_t *frame) {
    if (frame == NULL || frame->fb == NULL) {
        return NULL;
    }
    return ((const camera_fb_t *)frame->fb)->buf;
}

size_t cam_frame_size(const cam_frame_t *frame) {
    if (frame == NULL || frame->fb == NULL) {
        return 0;
    }
    return ((const camera_fb_t *)frame->fb)->len;
}

void cam_port_capture_release(cam_frame_t *frame) {
    if (frame == NULL || frame->fb == NULL) {
        return;
    }
    esp_camera_fb_return((camera_fb_t *)frame->fb);
    frame->fb = NULL;
}
