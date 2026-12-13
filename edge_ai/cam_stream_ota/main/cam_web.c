#include "cam_web.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "driver/gpio.h"
#include "esp_camera.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "cam_web";

/* ---- AI-Thinker ESP32-CAM Pinout ---------------------------------------- */
#define CAM_PIN_PWDN  32
#define CAM_PIN_RESET -1
#define CAM_PIN_XCLK  0
#define CAM_PIN_SIOD  26
#define CAM_PIN_SIOC  27
#define CAM_PIN_D7    35
#define CAM_PIN_D6    34
#define CAM_PIN_D5    39
#define CAM_PIN_D4    36
#define CAM_PIN_D3    21
#define CAM_PIN_D2    19
#define CAM_PIN_D1    18
#define CAM_PIN_D0    5
#define CAM_PIN_VSYNC 25
#define CAM_PIN_HREF  23
#define CAM_PIN_PCLK  22
#define CAM_PIN_FLASH 4

#define STREAM_BOUNDARY "123456789000000000000987654321"
static const char *STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" STREAM_BOUNDARY;
static const char *STREAM_BOUNDARY_HDR = "\r\n--" STREAM_BOUNDARY "\r\n";
static const char *STREAM_PART_HDR     = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

/* ---- Embedded Web UI (Live Stream + Capture + Flash + Wi-Fi OTA) -------- */
static const char INDEX_HTML[] =
    "<!DOCTYPE html><html lang='vi'><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>ESP32-CAM Edge AI — Stream & Wi-Fi OTA</title>"
    "<style>"
    "body{margin:0;font-family:system-ui,-apple-system,sans-serif;background:#0f172a;color:#e2e8f0;padding:20px}"
    ".wrap{max-width:780px;margin:0 auto}"
    "h1{font-size:20px;margin:0 0 12px;color:#38bdf8}"
    ".card{background:#1e293b;border:1px solid #334155;border-radius:12px;padding:16px;margin-bottom:16px}"
    "img{width:100%;max-height:520px;object-fit:contain;background:#020617;border-radius:8px;display:block}"
    ".row{display:flex;gap:10px;flex-wrap:wrap;margin-top:12px}"
    "button,a.btn{background:#0284c7;color:#fff;border:0;border-radius:8px;padding:10px 14px;font-size:14px;font-weight:600;cursor:pointer;text-decoration:none}"
    "button.sec{background:#475569}button.warn{background:#d97706}button:disabled{opacity:.5;cursor:not-allowed}"
    "input[type=file]{color:#cbd5e1;margin-top:8px}"
    "progress{width:100%;height:12px;margin-top:10px;display:none}"
    ".msg{margin-top:8px;font-size:13px;color:#94a3b8}"
    "</style></head><body><div class='wrap'>"
    "<h1>ESP32-CAM Edge AI — Stream & Wi-Fi OTA</h1>"
    "<div class='card'>"
    "<img id='stream' alt='Live Stream'>"
    "<div class='row'>"
    "<a class='btn' href='/capture' download='plate_sample.jpg'>Chup & Tai Anh Mau (.jpg)</a>"
    "<button class='warn' onclick='toggleFlash()'>Bat / Tat Flash (GPIO4)</button>"
    "<button class='sec' onclick='reloadStream()'>Tai lai Stream</button>"
    "</div></div>"
    "<div class='card'><strong>Cap nhat Firmware qua Wi-Fi (OTA)</strong>"
    "<div class='msg'>Chon file <code>.bin</code> da build tu ESP-IDF roi bam Nap Firmware.</div>"
    "<input type='file' id='fw' accept='.bin'><br>"
    "<div class='row'><button id='otaBtn' onclick='uploadOta()'>Nap Firmware (.bin)</button></div>"
    "<progress id='prog' max='100' value='0'></progress>"
    "<div class='msg' id='status'></div></div>"
    "</div><script>"
    "var flashOn=false;"
    "function streamUrl(){return location.protocol+'//'+location.hostname+':81/stream?t='+Date.now()}"
    "function reloadStream(){document.getElementById('stream').src=streamUrl()}"
    "reloadStream();"
    "function toggleFlash(){flashOn=!flashOn;fetch('/flash?on='+(flashOn?1:0))}"
    "function uploadOta(){"
    "var f=document.getElementById('fw').files[0];if(!f){alert('Chon file .bin truoc');return;}"
    "var btn=document.getElementById('otaBtn'),p=document.getElementById('prog'),s=document.getElementById('status');"
    "btn.disabled=true;p.style.display='block';p.value=0;s.textContent='Dang tai len '+f.size+' bytes...';"
    "var x=new XMLHttpRequest();x.open('POST','/ota',true);"
    "x.upload.onprogress=function(e){if(e.lengthComputable){var pct=Math.round(e.loaded*100/e.total);p.value=pct;s.textContent='Dang nap: '+pct+'%';}};"
    "x.onload=function(){btn.disabled=false;if(x.status===200){p.value=100;s.textContent='Thanh cong! Dang khoi dong lai...';setTimeout(reloadStream,5000);}else{s.textContent='Loi OTA: '+x.responseText;}};"
    "x.onerror=function(){btn.disabled=false;s.textContent='Mat ket noi trong luc nap OTA';};"
    "x.send(f);"
    "}"
    "</script></body></html>";

bool cam_web_init_camera(void) {
    gpio_config_t io = {
        .pin_bit_mask = 1ULL << CAM_PIN_FLASH,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    gpio_config(&io);
    gpio_set_level(CAM_PIN_FLASH, 0);

    bool has_psram = heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0;
    camera_config_t cfg = {
        .pin_pwdn     = CAM_PIN_PWDN,
        .pin_reset    = CAM_PIN_RESET,
        .pin_xclk     = CAM_PIN_XCLK,
        .pin_sccb_sda = CAM_PIN_SIOD,
        .pin_sccb_scl = CAM_PIN_SIOC,
        .pin_d7       = CAM_PIN_D7,
        .pin_d6       = CAM_PIN_D6,
        .pin_d5       = CAM_PIN_D5,
        .pin_d4       = CAM_PIN_D4,
        .pin_d3       = CAM_PIN_D3,
        .pin_d2       = CAM_PIN_D2,
        .pin_d1       = CAM_PIN_D1,
        .pin_d0       = CAM_PIN_D0,
        .pin_vsync    = CAM_PIN_VSYNC,
        .pin_href     = CAM_PIN_HREF,
        .pin_pclk     = CAM_PIN_PCLK,
        .xclk_freq_hz = 20000000,
        .ledc_timer   = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        .pixel_format = PIXFORMAT_JPEG,
        .frame_size   = has_psram ? FRAMESIZE_VGA : FRAMESIZE_QVGA,
        .jpeg_quality = 10,
        .fb_count     = has_psram ? 2 : 1,
        .fb_location  = has_psram ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM,
        .grab_mode    = CAMERA_GRAB_LATEST,
    };

    esp_err_t err = esp_camera_init(&cfg);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_camera_init that bai: %s", esp_err_to_name(err));
        return false;
    }
    ESP_LOGI(TAG, "Camera san sang (%s)", has_psram ? "VGA + PSRAM" : "QVGA + DRAM");
    return true;
}

static esp_err_t index_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t capture_handler(httpd_req_t *req) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=plate_sample.jpg");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    esp_err_t res = httpd_resp_send(req, (const char *)fb->buf, (ssize_t)fb->len);
    esp_camera_fb_return(fb);
    return res;
}

static esp_err_t flash_handler(httpd_req_t *req) {
    char q[32] = {0};
    int on = 0;
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) {
        char val[8] = {0};
        if (httpd_query_key_value(q, "on", val, sizeof(val)) == ESP_OK) {
            on = atoi(val) != 0 ? 1 : 0;
        }
    }
    gpio_set_level(CAM_PIN_FLASH, on);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, on ? "{\"flash\":true}" : "{\"flash\":false}");
}

static void reboot_task(void *arg) {
    (void)arg;
    vTaskDelay(pdMS_TO_TICKS(1000));
    esp_restart();
}

static esp_err_t ota_handler(httpd_req_t *req) {
    if (req->content_len <= 0) {
        httpd_resp_send_err(req, HTTPD_400_BAD_REQUEST, "Empty firmware body");
        return ESP_FAIL;
    }

    const esp_partition_t *update_part = esp_ota_get_next_update_partition(NULL);
    if (!update_part) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "No OTA partition");
        return ESP_FAIL;
    }

    esp_ota_handle_t ota_handle = 0;
    esp_err_t err = esp_ota_begin(update_part, OTA_WITH_SEQUENTIAL_WRITES, &ota_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_begin failed: %s", esp_err_to_name(err));
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA begin failed");
        return ESP_FAIL;
    }

    char *buf = malloc(4096);
    if (!buf) {
        esp_ota_abort(ota_handle);
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    int remaining = req->content_len;
    bool ok = true;
    while (remaining > 0) {
        int to_read = remaining > 4096 ? 4096 : remaining;
        int n = httpd_req_recv(req, buf, to_read);
        if (n <= 0) {
            if (n == HTTPD_SOCK_ERR_TIMEOUT) continue;
            ok = false;
            break;
        }
        if (esp_ota_write(ota_handle, buf, (size_t)n) != ESP_OK) {
            ok = false;
            break;
        }
        remaining -= n;
    }
    free(buf);

    if (!ok) {
        esp_ota_abort(ota_handle);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA write failed");
        return ESP_FAIL;
    }

    if (esp_ota_end(ota_handle) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Invalid firmware image");
        return ESP_FAIL;
    }

    if (esp_ota_set_boot_partition(update_part) != ESP_OK) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Set boot partition failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "OTA thanh cong (%d bytes) -> khoi dong lai...", req->content_len);
    httpd_resp_sendstr(req, "OK");
    xTaskCreate(reboot_task, "ota_reboot", 2048, NULL, 5, NULL);
    return ESP_OK;
}

static esp_err_t stream_handler(httpd_req_t *req) {
    char part_buf[128];
    httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    httpd_resp_set_hdr(req, "X-Framerate", "15");

    esp_err_t res = ESP_OK;
    while (res == ESP_OK) {
        camera_fb_t *fb = esp_camera_fb_get();
        if (!fb) {
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        res = httpd_resp_send_chunk(req, STREAM_BOUNDARY_HDR, strlen(STREAM_BOUNDARY_HDR));
        if (res == ESP_OK) {
            int hlen = snprintf(part_buf, sizeof(part_buf), STREAM_PART_HDR, (unsigned)fb->len);
            res = httpd_resp_send_chunk(req, part_buf, (ssize_t)hlen);
        }
        if (res == ESP_OK) {
            res = httpd_resp_send_chunk(req, (const char *)fb->buf, (ssize_t)fb->len);
        }
        esp_camera_fb_return(fb);
    }
    return res;
}

bool cam_web_start_servers(void) {
    httpd_handle_t web_srv = NULL;
    httpd_config_t web_cfg = HTTPD_DEFAULT_CONFIG();
    web_cfg.server_port = 80;
    web_cfg.ctrl_port = 32768;
    web_cfg.stack_size = 8192;

    if (httpd_start(&web_srv, &web_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "Khong mo duoc Web server port 80");
        return false;
    }

    const httpd_uri_t u_index   = {.uri = "/",        .method = HTTP_GET,  .handler = index_handler};
    const httpd_uri_t u_capture = {.uri = "/capture", .method = HTTP_GET,  .handler = capture_handler};
    const httpd_uri_t u_flash   = {.uri = "/flash",   .method = HTTP_GET,  .handler = flash_handler};
    const httpd_uri_t u_ota     = {.uri = "/ota",     .method = HTTP_POST, .handler = ota_handler};
    httpd_register_uri_handler(web_srv, &u_index);
    httpd_register_uri_handler(web_srv, &u_capture);
    httpd_register_uri_handler(web_srv, &u_flash);
    httpd_register_uri_handler(web_srv, &u_ota);

    httpd_handle_t stream_srv = NULL;
    httpd_config_t stream_cfg = HTTPD_DEFAULT_CONFIG();
    stream_cfg.server_port = 81;
    stream_cfg.ctrl_port = 32769;
    stream_cfg.stack_size = 6144;

    if (httpd_start(&stream_srv, &stream_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "Khong mo duoc Stream server port 81");
        return false;
    }

    const httpd_uri_t u_stream = {.uri = "/stream", .method = HTTP_GET, .handler = stream_handler};
    httpd_register_uri_handler(stream_srv, &u_stream);

    ESP_LOGI(TAG, "Web UI (port 80) + MJPEG Stream (port 81) da san sang");
    return true;
}
