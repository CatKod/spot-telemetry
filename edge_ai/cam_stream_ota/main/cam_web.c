#include "cam_web.h"

#include <stdarg.h>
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
#include "esp_timer.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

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

/* ---- Thong so toi uu chong lag ------------------------------------------ */
#define DEFAULT_FRAME_SIZE   FRAMESIZE_QVGA /* 320x240: nhe & muot */
#define DEFAULT_JPEG_QUALITY 15             /* 0..63, cao hon = nhe hon */
#define DEFAULT_XCLK_HZ      12000000       /* 12 MHz: mat chip, it nhieu */
#define DEFAULT_TARGET_FPS   8              /* Gioi han ~8 FPS chong nghen TCP */

static int s_target_fps = DEFAULT_TARGET_FPS;
static framesize_t s_cur_size = DEFAULT_FRAME_SIZE;
static uint32_t s_frames_sent = 0;
static uint32_t s_drop_count = 0;
static float s_fps_actual = 0.0f;
static bool s_has_psram = false;
static volatile bool s_ota_in_progress = false;
static volatile bool s_ocr_in_progress = false;

#define OCR_FLASH_RETRY_THRESHOLD 0.75f
#define OCR_FLASH_WARMUP_MS       150
#define OCR_FLASH_FLUSH_FRAMES    2
#define OCR_FLASH_MAX_ON_US       380000LL

/* ---- Ring-buffer log de debug online (khong can UART) ------------------- */
#define LOG_RING_SIZE 8192
static char s_log_ring[LOG_RING_SIZE];
static size_t s_log_head = 0;
static size_t s_log_len = 0;
static SemaphoreHandle_t s_log_mux;
static vprintf_like_t s_orig_vprintf = NULL;

static int web_log_vprintf(const char *fmt, va_list args) {
    char line[256];
    va_list copy;
    va_copy(copy, args);
    int n = vsnprintf(line, sizeof(line), fmt, copy);
    va_end(copy);

    if (n > 0 && s_log_mux && xSemaphoreTake(s_log_mux, 0) == pdTRUE) {
        size_t len = (size_t)(n >= (int)sizeof(line) ? (int)sizeof(line) - 1 : n);
        for (size_t i = 0; i < len; i++) {
            s_log_ring[s_log_head] = line[i];
            s_log_head = (s_log_head + 1) % LOG_RING_SIZE;
            if (s_log_len < LOG_RING_SIZE) {
                s_log_len++;
            }
        }
        xSemaphoreGive(s_log_mux);
    }

    if (s_orig_vprintf) {
        return s_orig_vprintf(fmt, args);
    }
    return vprintf(fmt, args);
}

void cam_web_init_log_hook(void) {
    if (!s_log_mux) {
        s_log_mux = xSemaphoreCreateMutex();
        s_orig_vprintf = esp_log_set_vprintf(web_log_vprintf);
    }
}

#define STREAM_BOUNDARY "123456789000000000000987654321"
static const char *STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" STREAM_BOUNDARY;
static const char *STREAM_BOUNDARY_HDR = "\r\n--" STREAM_BOUNDARY "\r\n";
static const char *STREAM_PART_HDR     = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

/* ---- Embedded Web UI (Stream + Capture + Config + Debug Online + OTA) --- */
static const char INDEX_HTML[] =
    "<!DOCTYPE html><html lang='vi'><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>ESP32-CAM Edge AI — Stream, Debug & OTA</title>"
    "<style>"
    "body{margin:0;font-family:system-ui,-apple-system,sans-serif;background:#0f172a;color:#e2e8f0;padding:16px}"
    ".wrap{max-width:860px;margin:0 auto}"
    "h1{font-size:19px;margin:0 0 12px;color:#38bdf8}"
    ".card{background:#1e293b;border:1px solid #334155;border-radius:12px;padding:14px;margin-bottom:14px}"
    "img{width:100%;max-height:460px;object-fit:contain;background:#020617;border-radius:8px;display:block}"
    ".row{display:flex;gap:8px;flex-wrap:wrap;margin-top:10px;align-items:center}"
    "button,a.btn,select{background:#0284c7;color:#fff;border:0;border-radius:8px;padding:8px 12px;font-size:13px;font-weight:600;cursor:pointer;text-decoration:none}"
    "select{background:#334155;border:1px solid #475569}"
    "button.sec{background:#475569}button.warn{background:#d97706}button:disabled{opacity:.5;cursor:not-allowed}"
    ".stats{display:grid;grid-template-columns:repeat(auto-fit,minmax(130px,1fr));gap:8px;margin-top:10px}"
    ".stat{background:#0f172a;border:1px solid #334155;border-radius:8px;padding:8px 10px;font-size:12px}"
    ".stat b{display:block;font-size:15px;color:#38bdf8;margin-top:2px}"
    "pre{background:#020617;color:#94a3b8;border:1px solid #334155;border-radius:8px;padding:10px;height:180px;overflow:auto;font-size:11px;line-height:1.4;margin:10px 0 0;white-space:pre-wrap}"
    "input[type=file]{color:#cbd5e1;margin-top:8px}"
    "progress{width:100%;height:12px;margin-top:10px;display:none}"
    ".msg{margin-top:6px;font-size:13px;color:#94a3b8}"
    "</style></head><body><div class='wrap'>"
    "<h1>ESP32-CAM Edge AI — Stream, Debug Online & Wi-Fi OTA</h1>"
    "<div class='card'>"
    "<img id='stream' alt='Live Stream'>"
    "<div class='row'>"
    "<a class='btn' href='/capture' download='plate_sample.jpg'>Chup Anh Mau (.jpg)</a>"
    "<button onclick='runOcr()' id='ocrBtn'>Test OCR</button>"
    "<button class='warn' onclick='toggleFlash()'>Flash (GPIO4)</button>"
    "<button class='sec' onclick='reloadStream()'>Tai lai Stream</button>"
    "<select id='res' onchange='setCfg()'><option value='qvga' selected>QVGA 320x240 (Muot)</option><option value='hvga'>HVGA 480x320</option><option value='vga'>VGA 640x480 (Net)</option></select>"
    "<select id='fps' onchange='setCfg()'><option value='5'>5 FPS</option><option value='8' selected>8 FPS</option><option value='12'>12 FPS</option></select>"
    "</div><div class='msg' id='ocrRes'>OCR: san sang (bam Test OCR de doc bien so)</div></div>"
    "<div class='card'><strong>Debug Online (khong can UART)</strong>"
    "<div class='stats'>"
    "<div class='stat'>FPS thuc te<b id='s_fps'>--</b></div>"
    "<div class='stat'>Wi-Fi RSSI<b id='s_rssi'>--</b></div>"
    "<div class='stat'>Free Heap<b id='s_heap'>--</b></div>"
    "<div class='stat'>Free PSRAM<b id='s_psram'>--</b></div>"
    "<div class='stat'>Uptime<b id='s_up'>--</b></div>"
    "<div class='stat'>Frames / Drop<b id='s_cnt'>--</b></div>"
    "</div>"
    "<pre id='logs'>Dang tai log...</pre></div>"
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
    "function runOcr(){"
    "var b=document.getElementById('ocrBtn'),r=document.getElementById('ocrRes');"
    "b.disabled=true;r.textContent='Dang chay SpotLPR-V3 INT8 (tam dung stream)...';"
    "fetch('/ocr').then(async x=>{if(!x.ok)throw new Error(await x.text());return x.json();}).then(d=>{"
    "b.disabled=false;"
    "r.textContent='Bien so: '+(d.plate||'--')+' | Conf: '+(d.confidence*100).toFixed(1)+'% | Flash: '+(d.flash_used?'CO':'Khong')+' | S1: '+d.stage1_ms+'ms | S2: '+d.stage2_ms+'ms | Arena: '+Math.round(d.arena_used_bytes/1024)+'KB ('+d.arena_loc+') | DRAM: '+Math.round(d.free_dram/1024)+'KB';"
    "setTimeout(reloadStream,300);"
    "}).catch(e=>{b.disabled=false;r.textContent='Loi OCR: '+e;});}"
    "function setCfg(){var r=document.getElementById('res').value,f=document.getElementById('fps').value;fetch('/config?size='+r+'&fps='+f)}"
    "function refreshDebug(){"
    "fetch('/health').then(r=>r.json()).then(d=>{"
    "document.getElementById('s_fps').textContent=d.fps_actual.toFixed(1);"
    "document.getElementById('s_rssi').textContent=d.rssi+' dBm';"
    "document.getElementById('s_heap').textContent=Math.round(d.free_heap/1024)+' KB';"
    "document.getElementById('s_psram').textContent=Math.round(d.free_psram/1024)+' KB';"
    "document.getElementById('s_up').textContent=d.uptime_sec+' s';"
    "document.getElementById('s_cnt').textContent=d.frames_sent+' / '+d.drop_count;"
    "}).catch(()=>{});"
    "fetch('/logs').then(r=>r.text()).then(t=>{"
    "var el=document.getElementById('logs');var atBot=el.scrollTop+el.clientHeight>=el.scrollHeight-20;"
    "el.textContent=t;if(atBot)el.scrollTop=el.scrollHeight;"
    "}).catch(()=>{});"
    "}"
    "setInterval(refreshDebug,2000);refreshDebug();"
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

    s_has_psram = heap_caps_get_total_size(MALLOC_CAP_SPIRAM) > 0;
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
        .xclk_freq_hz = DEFAULT_XCLK_HZ,
        .ledc_timer   = LEDC_TIMER_0,
        .ledc_channel = LEDC_CHANNEL_0,
        .pixel_format = PIXFORMAT_JPEG,
        /* Cap phat frame buffer trong PSRAM theo kich thuoc SVGA (96KB) de doi len VGA/HVGA runtime khong bi FB-OVF. */
        .frame_size   = s_has_psram ? FRAMESIZE_SVGA : DEFAULT_FRAME_SIZE,
        .jpeg_quality = DEFAULT_JPEG_QUALITY,
        .fb_count     = s_has_psram ? 2 : 1,
        .fb_location  = s_has_psram ? CAMERA_FB_IN_PSRAM : CAMERA_FB_IN_DRAM,
        .grab_mode    = CAMERA_GRAB_LATEST,
    };

    /* Reset SCCB I2C pins & power-cycle OV2640 qua PWDN (GPIO32), thu toi da 3 lan sau SW reset / OTA */
    esp_err_t err = ESP_FAIL;
    for (int attempt = 1; attempt <= 3; attempt++) {
        gpio_reset_pin((gpio_num_t)CAM_PIN_SIOD);
        gpio_reset_pin((gpio_num_t)CAM_PIN_SIOC);
        gpio_config_t pwdn_io = {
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
        if (err == ESP_OK) break;
        ESP_LOGW(TAG, "esp_camera_init lan %d that bai (%s), thu lai...", attempt, esp_err_to_name(err));
        esp_camera_deinit();
        vTaskDelay(pdMS_TO_TICKS(200));
    }
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_camera_init that bai: %s", esp_err_to_name(err));
        return false;
    }
    /* Mac dinh boot o QVGA cho muot; buffer PSRAM van du cho VGA. */
    sensor_t *s = esp_camera_sensor_get();
    if (s) {
        s->set_framesize(s, DEFAULT_FRAME_SIZE);
    }
    s_cur_size = DEFAULT_FRAME_SIZE;
    ESP_LOGI(TAG, "Camera san sang: boot QVGA (max buf=%s), quality=%d, XCLK=%dMHz, target=%d FPS, PSRAM=%s",
             s_has_psram ? "SVGA" : "QVGA", DEFAULT_JPEG_QUALITY, DEFAULT_XCLK_HZ / 1000000,
             s_target_fps, s_has_psram ? "yes" : "no");
    return true;
}

static esp_err_t index_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t capture_handler(httpd_req_t *req) {
    if (s_ota_in_progress) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA in progress");
        return ESP_FAIL;
    }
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

static esp_err_t config_handler(httpd_req_t *req) {
    char q[64] = {0};
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) {
        char val[16] = {0};
        sensor_t *s = esp_camera_sensor_get();
        if (s && httpd_query_key_value(q, "size", val, sizeof(val)) == ESP_OK) {
            if (strcmp(val, "vga") == 0 && s_has_psram) {
                s_cur_size = FRAMESIZE_VGA;
            } else if (strcmp(val, "hvga") == 0 && s_has_psram) {
                s_cur_size = FRAMESIZE_HVGA;
            } else {
                s_cur_size = FRAMESIZE_QVGA;
            }
            s->set_framesize(s, s_cur_size);
            ESP_LOGI(TAG, "Doi do phan giai -> %s", val);
        }
        if (httpd_query_key_value(q, "fps", val, sizeof(val)) == ESP_OK) {
            int fps = atoi(val);
            if (fps >= 1 && fps <= 20) {
                s_target_fps = fps;
                ESP_LOGI(TAG, "Doi target FPS -> %d", s_target_fps);
            }
        }
    }
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

static const char *reset_reason_str(esp_reset_reason_t r) {
    switch (r) {
        case ESP_RST_POWERON:  return "poweron";
        case ESP_RST_SW:       return "sw_reset";
        case ESP_RST_PANIC:    return "panic";
        case ESP_RST_INT_WDT:  return "int_wdt";
        case ESP_RST_TASK_WDT: return "task_wdt";
        case ESP_RST_BROWNOUT: return "brownout";
        default:               return "other";
    }
}

static esp_err_t health_handler(httpd_req_t *req) {
    wifi_ap_record_t ap = {0};
    int rssi = 0;
    if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
        rssi = ap.rssi;
    }
    uint32_t free_heap = (uint32_t)esp_get_free_heap_size();
    uint32_t min_heap  = (uint32_t)esp_get_minimum_free_heap_size();
    uint32_t free_psram = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    int64_t up_sec = esp_timer_get_time() / 1000000LL;

    char json[320];
    snprintf(json, sizeof(json),
             "{\"uptime_sec\":%lld,\"rssi\":%d,\"free_heap\":%lu,\"min_free_heap\":%lu,"
             "\"free_psram\":%lu,\"target_fps\":%d,\"fps_actual\":%.2f,"
             "\"frames_sent\":%lu,\"drop_count\":%lu,\"reset_reason\":\"%s\"}",
             (long long)up_sec, rssi, (unsigned long)free_heap, (unsigned long)min_heap,
             (unsigned long)free_psram, s_target_fps, (double)s_fps_actual,
             (unsigned long)s_frames_sent, (unsigned long)s_drop_count,
             reset_reason_str(esp_reset_reason()));

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    return httpd_resp_sendstr(req, json);
}

static esp_err_t logs_handler(httpd_req_t *req) {
    char *out = malloc(LOG_RING_SIZE + 1);
    if (!out) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    size_t len = 0;
    if (s_log_mux && xSemaphoreTake(s_log_mux, pdMS_TO_TICKS(100)) == pdTRUE) {
        len = s_log_len;
        size_t start = (s_log_head + LOG_RING_SIZE - len) % LOG_RING_SIZE;
        for (size_t i = 0; i < len; i++) {
            out[i] = s_log_ring[(start + i) % LOG_RING_SIZE];
        }
        xSemaphoreGive(s_log_mux);
    }
    out[len] = '\0';

    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    esp_err_t res = httpd_resp_send(req, out, (ssize_t)len);
    free(out);
    return res;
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

    ESP_LOGI(TAG, "Bat dau OTA (%d bytes): tam dung stream & camera DMA...", req->content_len);
    s_ota_in_progress = true;
    vTaskDelay(pdMS_TO_TICKS(150));
    esp_camera_deinit();

    const esp_partition_t *update_part = esp_ota_get_next_update_partition(NULL);
    if (!update_part) {
        s_ota_in_progress = false;
        cam_web_init_camera();
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "No OTA partition");
        return ESP_FAIL;
    }

    esp_ota_handle_t ota_handle = 0;
    esp_err_t err = esp_ota_begin(update_part, OTA_WITH_SEQUENTIAL_WRITES, &ota_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "esp_ota_begin failed: %s", esp_err_to_name(err));
        s_ota_in_progress = false;
        cam_web_init_camera();
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA begin failed");
        return ESP_FAIL;
    }

    char *buf = malloc(4096);
    if (!buf) {
        esp_ota_abort(ota_handle);
        s_ota_in_progress = false;
        cam_web_init_camera();
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    int remaining = req->content_len;
    bool ok = true;
    int chunks = 0;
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
        if ((++chunks & 0x07) == 0) {
            vTaskDelay(1); /* Nhuong RTOS idle/WDT trong luc ghi flash */
        }
    }
    free(buf);

    if (!ok) {
        esp_ota_abort(ota_handle);
        s_ota_in_progress = false;
        cam_web_init_camera();
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA write failed");
        return ESP_FAIL;
    }

    if (esp_ota_end(ota_handle) != ESP_OK) {
        s_ota_in_progress = false;
        cam_web_init_camera();
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Invalid firmware image");
        return ESP_FAIL;
    }

    if (esp_ota_set_boot_partition(update_part) != ESP_OK) {
        s_ota_in_progress = false;
        cam_web_init_camera();
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Set boot partition failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "OTA thanh cong (%d bytes) -> khoi dong lai...", req->content_len);
    httpd_resp_sendstr(req, "OK");
    xTaskCreatePinnedToCore(reboot_task, "ota_reboot", 2048, NULL, 5, NULL, 0);
    return ESP_OK;
}

static bool capture_and_ocr_once(ocr_result_t *res) {
    camera_fb_t *fb = esp_camera_fb_get();
    if (!fb) {
        ESP_LOGE(TAG, "esp_camera_fb_get() that bai trong OCR");
        return false;
    }
    bool ok = ocr_engine_run_jpeg(fb->buf, fb->len, res);
    esp_camera_fb_return(fb);
    return ok;
}

bool cam_port_ocr_read(ocr_result_t *out) {
    if (!out || s_ota_in_progress) return false;
    memset(out, 0, sizeof(*out));

    /* Tam dung MJPEG stream de nhuong DRAM noi & DMA cho TFLite Micro */
    s_ocr_in_progress = true;
    vTaskDelay(pdMS_TO_TICKS(120));

    /* ---- Pass 1: Chup khong Flash (GPIO4 = LOW) ---- */
    gpio_set_level(CAM_PIN_FLASH, 0);
    ocr_result_t pass1 = {0};
    bool ok1 = capture_and_ocr_once(&pass1);
    pass1.flash_used = false;

    if (!ok1) {
        s_ocr_in_progress = false;
        return false;
    }

    *out = pass1;

    /* ---- Pass 2: Flash-Retry neu confidence < 0.75 ---- */
    if (pass1.confidence < OCR_FLASH_RETRY_THRESHOLD) {
        ESP_LOGW(TAG, "Pass 1 conf=%.3f < %.2f -> Kich hoat Pass 2 (Bat Flash GPIO4)",
                 (double)pass1.confidence, (double)OCR_FLASH_RETRY_THRESHOLD);

        int64_t t_flash_on = esp_timer_get_time();
        gpio_set_level(CAM_PIN_FLASH, 1);
        vTaskDelay(pdMS_TO_TICKS(OCR_FLASH_WARMUP_MS));

        /* Bo 2 frame DMA cu truoc khi lay frame co anh sang flash */
        for (int i = 0; i < OCR_FLASH_FLUSH_FRAMES; i++) {
            if ((esp_timer_get_time() - t_flash_on) >= OCR_FLASH_MAX_ON_US) break;
            camera_fb_t *stale = esp_camera_fb_get();
            if (stale) esp_camera_fb_return(stale);
        }

        camera_fb_t *fb2 = esp_camera_fb_get();
        /* Tat ngay Flash truoc khi chay suy luan de dam bao thoi gian sang < 400 ms */
        gpio_set_level(CAM_PIN_FLASH, 0);
        int64_t flash_on_ms = (esp_timer_get_time() - t_flash_on) / 1000LL;
        ESP_LOGI(TAG, "Flash LED da tat sau %lld ms", (long long)flash_on_ms);

        if (fb2) {
            ocr_result_t pass2 = {0};
            bool ok2 = ocr_engine_run_jpeg(fb2->buf, fb2->len, &pass2);
            esp_camera_fb_return(fb2);
            if (ok2 && pass2.confidence > pass1.confidence) {
                pass2.flash_used = true;
                *out = pass2;
                ESP_LOGI(TAG, "Chon Pass 2 (Flash): '%s' (%.3f > %.3f)",
                         pass2.plate, (double)pass2.confidence, (double)pass1.confidence);
            } else {
                ESP_LOGI(TAG, "Giu Pass 1 (No-Flash): '%s' (%.3f >= %.3f)",
                         pass1.plate, (double)pass1.confidence, (double)pass2.confidence);
            }
        }
    }

    s_ocr_in_progress = false;
    return true;
}

static esp_err_t ocr_handler(httpd_req_t *req) {
    if (s_ota_in_progress) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA in progress");
        return ESP_FAIL;
    }
    ocr_result_t res = {0};
    if (!cam_port_ocr_read(&res)) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OCR failed");
        return ESP_FAIL;
    }
    char json[416];
    snprintf(json, sizeof(json),
             "{\"plate\":\"%s\",\"confidence\":%.4f,\"flash_used\":%s,"
             "\"roi\":[%d,%d,%d,%d],\"stage1_ms\":%lu,\"stage2_ms\":%lu,"
             "\"arena_used_bytes\":%lu,\"arena_loc\":\"%s\",\"free_dram\":%lu,\"free_dram_min\":%lu}",
             res.plate, (double)res.confidence, res.flash_used ? "true" : "false",
             res.roi.x0, res.roi.y0, res.roi.x1, res.roi.y1,
             (unsigned long)res.stage1_ms, (unsigned long)res.stage2_ms,
             (unsigned long)res.arena_used_bytes, res.arena_in_dram ? "INTERNAL_DRAM" : "PSRAM",
             (unsigned long)res.free_dram_after, (unsigned long)res.free_dram_min);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    return httpd_resp_sendstr(req, json);
}

static esp_err_t stream_handler(httpd_req_t *req) {
    char part_buf[128];
    int sockfd = httpd_req_to_sockfd(req);
    int nodelay = 1;
    setsockopt(sockfd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));

    httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

    esp_err_t res = ESP_OK;
    int64_t win_start = esp_timer_get_time();
    uint32_t win_frames = 0;

    while (res == ESP_OK && !s_ota_in_progress && !s_ocr_in_progress) {
        int64_t t0 = esp_timer_get_time();
        camera_fb_t *fb = esp_camera_fb_get();
        if (!fb) {
            s_drop_count++;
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

        if (res == ESP_OK) {
            s_frames_sent++;
            win_frames++;
            int64_t now = esp_timer_get_time();
            int64_t win_us = now - win_start;
            if (win_us >= 2000000LL) {
                s_fps_actual = (float)win_frames * 1000000.0f / (float)win_us;
                win_start = now;
                win_frames = 0;
            }
            /* Gioi han FPS & nhuong CPU cho Wi-Fi stack chong nghen TCP. */
            int min_period_ms = 1000 / (s_target_fps > 0 ? s_target_fps : 8);
            int elapsed_ms = (int)((now - t0) / 1000LL);
            int delay_ms = min_period_ms - elapsed_ms;
            vTaskDelay(pdMS_TO_TICKS(delay_ms > 20 ? delay_ms : 20));
        }
    }
    return res;
}

bool cam_web_start_servers(void) {
    httpd_handle_t web_srv = NULL;
    httpd_config_t web_cfg = HTTPD_DEFAULT_CONFIG();
    web_cfg.server_port = 80;
    web_cfg.ctrl_port = 32768;
    web_cfg.stack_size = 14336; /* Du stack cho TFLite Micro + Stage-1 OCR + OTA */
    web_cfg.max_uri_handlers = 12;
    web_cfg.core_id = 0; /* Ghim Web/OTA chung Core 0 voi Wi-Fi/lwIP */
    web_cfg.lru_purge_enable = true;
    web_cfg.max_open_sockets = 7;
    web_cfg.recv_wait_timeout = 15;
    web_cfg.send_wait_timeout = 15;

    if (httpd_start(&web_srv, &web_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "Khong mo duoc Web server port 80");
        return false;
    }

    const httpd_uri_t u_index   = {.uri = "/",        .method = HTTP_GET,  .handler = index_handler};
    const httpd_uri_t u_capture = {.uri = "/capture", .method = HTTP_GET,  .handler = capture_handler};
    const httpd_uri_t u_flash   = {.uri = "/flash",   .method = HTTP_GET,  .handler = flash_handler};
    const httpd_uri_t u_config  = {.uri = "/config",  .method = HTTP_GET,  .handler = config_handler};
    const httpd_uri_t u_health  = {.uri = "/health",  .method = HTTP_GET,  .handler = health_handler};
    const httpd_uri_t u_logs    = {.uri = "/logs",    .method = HTTP_GET,  .handler = logs_handler};
    const httpd_uri_t u_ocr     = {.uri = "/ocr",     .method = HTTP_GET,  .handler = ocr_handler};
    const httpd_uri_t u_ota     = {.uri = "/ota",     .method = HTTP_POST, .handler = ota_handler};
    httpd_register_uri_handler(web_srv, &u_index);
    httpd_register_uri_handler(web_srv, &u_capture);
    httpd_register_uri_handler(web_srv, &u_flash);
    httpd_register_uri_handler(web_srv, &u_config);
    httpd_register_uri_handler(web_srv, &u_health);
    httpd_register_uri_handler(web_srv, &u_logs);
    httpd_register_uri_handler(web_srv, &u_ocr);
    httpd_register_uri_handler(web_srv, &u_ota);

    httpd_handle_t stream_srv = NULL;
    httpd_config_t stream_cfg = HTTPD_DEFAULT_CONFIG();
    stream_cfg.server_port = 81;
    stream_cfg.ctrl_port = 32769;
    stream_cfg.stack_size = 6144;
    stream_cfg.core_id = 1; /* Ghim MJPEG Stream len Core 1 cung Camera DMA */
    stream_cfg.lru_purge_enable = true;
    stream_cfg.max_open_sockets = 3;
    stream_cfg.send_wait_timeout = 3;
    stream_cfg.recv_wait_timeout = 3;

    if (httpd_start(&stream_srv, &stream_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "Khong mo duoc Stream server port 81");
        return false;
    }

    const httpd_uri_t u_stream = {.uri = "/stream", .method = HTTP_GET, .handler = stream_handler};
    httpd_register_uri_handler(stream_srv, &u_stream);

    ESP_LOGI(TAG, "Web UI + Debug Online (port 80) + MJPEG Stream (port 81) san sang");
    return true;
}
