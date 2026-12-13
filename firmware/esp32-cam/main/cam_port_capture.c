/**
 * @file cam_port_capture.c
 * @brief ESP32-CAM AI-Thinker + OV2640 qua component `espressif/esp32-camera`.
 *
 * Chan theo pinout chuan cua board AI-Thinker (xem docs/pinout-diagram.md).
 * Flash LED nam tren GPIO4 cua board, PWDN o GPIO32.
 *
 * Nguon goc: `edge_ai/cam_stream_ota/main/cam_web.c` — da chay that tren board
 * (PWDN power-cycle 3 lan, XCLK 12 MHz, buffer PSRAM SVGA de doi VGA runtime).
 */

#include "cam_port_capture.h"

#include <string.h>

#include "driver/gpio.h"
#include "esp_camera.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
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
 * 12 MHz: mat chip AI-Thinker, it nhieu hon 20 MHz. Da do tren board that.
 * 20 MHz chi on dinh tren board co module cam chat luong cao.
 */
#define CAM_XCLK_HZ 12000000
#define CAM_JPEG_QUALITY 12
#define CAM_BOOT_FRAMESIZE FRAMESIZE_QVGA
#define CAM_MAX_FRAMESIZE FRAMESIZE_SVGA

/** Thoi gian bat Flash toi da (us) — tren 400 ms de brownout board cap USB. */
#define CAM_FLASH_MAX_ON_US 380000LL
#define CAM_FLASH_WARMUP_MS 150
#define CAM_FLASH_FLUSH_FRAMES 2

/**
 * Handle mo: thuc chat la `camera_fb_t *`, nhung khong lo kieu do ra header
 * de main/OCR khong phai include `esp_camera.h`.
 */
struct cam_frame {
    void *fb; /**< camera_fb_t *; NULL nghia la khung da duoc tra. */
};

static bool s_ready;
static bool s_has_psram;
static int s_framesize = CAM_BOOT_FRAMESIZE;

/** Mot handle tai su dung: moi lan chi giu toi da mot khung. */
static struct cam_frame s_frame;

/**
 * Tuan tu hoa truy cap driver camera. `esp_camera_fb_get()` khong thread-safe
 * khi hai task cung lay khung (MJPEG stream core 1 va OCR core 1), va mot
 * khung chua tra se lam `fb_get` ke tiep tra NULL.
 */
static SemaphoreHandle_t s_cam_mux;

static void flash_gpio_init(void) {
    const gpio_config_t flash_cfg = {
        .pin_bit_mask = 1ULL << CAM_PIN_FLASH,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&flash_cfg);
    gpio_set_level(CAM_PIN_FLASH, 0);
}

static bool init_once(void) {
    s_has_psram = heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0;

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
    cfg.xclk_freq_hz = CAM_XCLK_HZ;
    cfg.pixel_format = PIXFORMAT_JPEG;
    /*
     * Cap frame buffer theo SVGA khi co PSRAM: duoc phep doi len VGA runtime
     * qua /config ma khong bi FB-OVF. Khong co PSRAM thi giu QVGA trong DRAM.
     */
    cfg.frame_size = s_has_psram ? CAM_MAX_FRAMESIZE : CAM_BOOT_FRAMESIZE;
    cfg.jpeg_quality = CAM_JPEG_QUALITY;
    cfg.fb_count = s_has_psram ? 2 : 1;
    cfg.fb_location = s_has_psram ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM;
    cfg.grab_mode = CAMERA_GRAB_LATEST;

    /* PWDN power-cycle 3 lan: OV2640 co the treo sau SW reset / OTA. */
    esp_err_t err = ESP_FAIL;
    for (int attempt = 1; attempt <= 3; attempt++) {
        gpio_reset_pin((gpio_num_t)CAM_PIN_SIOD);
        gpio_reset_pin((gpio_num_t)CAM_PIN_SIOC);
        const gpio_config_t pwdn_io = {
            .pin_bit_mask = 1ULL << CAM_PIN_PWDN,
            .mode = GPIO_MODE_OUTPUT,
            .pull_up_en = GPIO_PULLUP_DISABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        gpio_config(&pwdn_io);
        gpio_set_level(CAM_PIN_PWDN, 1);
        vTaskDelay(pdMS_TO_TICKS(100));
        gpio_set_level(CAM_PIN_PWDN, 0);
        vTaskDelay(pdMS_TO_TICKS(100));

        err = esp_camera_init(&cfg);
        if (err == ESP_OK) {
            break;
        }
        ESP_LOGW(TAG, "esp_camera_init lan %d that bai (%s), thu lai...", attempt,
                 esp_err_to_name(err));
        esp_camera_deinit();
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_camera_init that bai: %s", esp_err_to_name(err));
        return false;
    }

    /* Boot o QVGA cho muot; buffer PSRAM van du cho VGA khi can. */
    sensor_t *s = esp_camera_sensor_get();
    if (s != NULL) {
        s->set_framesize(s, CAM_BOOT_FRAMESIZE);
        /* Anh bien so: khong lat, tuong phan hoi cao. */
        s->set_vflip(s, 0);
        s->set_hmirror(s, 0);
        s->set_brightness(s, 0);
        s->set_contrast(s, 1);
        s->set_saturation(s, 0);
        s->set_gain_ctrl(s, 1);
        s->set_exposure_ctrl(s, 1);
        s->set_whitebal(s, 1);
        s->set_awb_gain(s, 1);
    }
    s_framesize = CAM_BOOT_FRAMESIZE;

    ESP_LOGI(TAG, "camera san sang: QVGA JPEG (buffer toi da %s), XCLK=%dMHz, PSRAM=%s",
             s_has_psram ? "SVGA" : "QVGA", CAM_XCLK_HZ / 1000000,
             s_has_psram ? "co" : "khong");
    return true;
}

bool cam_port_capture_init(void) {
    if (s_cam_mux == NULL) {
        s_cam_mux = xSemaphoreCreateMutex();
        if (s_cam_mux == NULL) {
            ESP_LOGE(TAG, "khong tao duoc mutex camera");
            return false;
        }
    }
    flash_gpio_init();
    s_frame.fb = NULL;
    s_ready = init_once();
    return s_ready;
}

bool cam_port_capture_ready(void) { return s_ready; }

bool cam_port_capture_reinit(void) {
    if (s_ready) {
        return true;
    }
    s_frame.fb = NULL;
    s_ready = init_once();
    return s_ready;
}

void cam_port_capture_deinit(void) {
    if (!s_ready) {
        return;
    }
    if (s_cam_mux != NULL) {
        (void)xSemaphoreTake(s_cam_mux, portMAX_DELAY);
    }
    if (s_frame.fb != NULL) {
        esp_camera_fb_return((camera_fb_t *)s_frame.fb);
        s_frame.fb = NULL;
    }
    esp_camera_deinit();
    s_ready = false;
    if (s_cam_mux != NULL) {
        xSemaphoreGive(s_cam_mux);
    }
}

void cam_port_capture_set_flash(bool on) { gpio_set_level(CAM_PIN_FLASH, on ? 1 : 0); }

bool cam_port_capture_jpeg(bool flash, cam_frame_t **out) {
    if (out == NULL) {
        return false;
    }
    *out = NULL;
    if (!s_ready || s_cam_mux == NULL) {
        return false;
    }
    if (xSemaphoreTake(s_cam_mux, pdMS_TO_TICKS(3000)) != pdTRUE) {
        ESP_LOGW(TAG, "camera dang ban, bo qua lan chup nay");
        return false;
    }

    if (s_frame.fb != NULL) {
        /* Khung truoc chua tra - tra ho truoc khi chup khung moi. */
        ESP_LOGW(TAG, "khung truoc chua release, tra ho");
        esp_camera_fb_return((camera_fb_t *)s_frame.fb);
        s_frame.fb = NULL;
    }

    const int64_t t_flash_on = esp_timer_get_time();

    if (flash) {
        gpio_set_level(CAM_PIN_FLASH, 1);
        vTaskDelay(pdMS_TO_TICKS(CAM_FLASH_WARMUP_MS));
        /* Bo 2 khung DMA cu truoc khi lay khung co anh sang flash. */
        for (int i = 0; i < CAM_FLASH_FLUSH_FRAMES; i++) {
            if ((esp_timer_get_time() - t_flash_on) >= CAM_FLASH_MAX_ON_US) {
                break;
            }
            camera_fb_t *stale = esp_camera_fb_get();
            if (stale != NULL) {
                esp_camera_fb_return(stale);
            }
        }
    }

    camera_fb_t *fb = esp_camera_fb_get();
    if (flash) {
        /* Tat ngay sau khi lay framebuffer: thoi gian sang < 400 ms. */
        gpio_set_level(CAM_PIN_FLASH, 0);
        ESP_LOGI(TAG, "Flash bat %lld ms", (long long)((esp_timer_get_time() - t_flash_on) / 1000));
    }
    xSemaphoreGive(s_cam_mux);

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

int cam_port_capture_framesize(void) { return s_framesize; }

bool cam_port_capture_set_framesize(int framesize) {
    if (!s_ready) {
        return false;
    }
    if (framesize != FRAMESIZE_QVGA && !s_has_psram) {
        /* Khong co PSRAM thi buffer da cap khong du cho HVGA/VGA. */
        ESP_LOGW(TAG, "khong co PSRAM: chi ho tro QVGA");
        return false;
    }
    sensor_t *s = esp_camera_sensor_get();
    if (s == NULL) {
        return false;
    }
    if (s->set_framesize(s, (framesize_t)framesize) != 0) {
        return false;
    }
    s_framesize = framesize;
    ESP_LOGI(TAG, "doi do phan giai -> %d", framesize);
    return true;
}
