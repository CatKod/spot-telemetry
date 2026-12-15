/**
 * @file cam_web.c
 * @brief Web UI + Debug Online (`/health`, `/logs`) + Wi-Fi OTA (`POST /ota`).
 *
 * Nguon goc: `edge_ai/cam_stream_ota/main/cam_web.c` — ban da chay that tren
 * board. Khac biet:
 *   - Dung `cam_port_capture` (adapter cua firmware) thay vi goi truc tiep
 *     `esp_camera_*`, de chi mot noi giu framebuffer.
 *   - Dung `cam_port_ocr_capture` (2-Pass Flash-Retry) thay vi ban copy trong
 *     file web.
 *   - `/health` gop ca `cam_health` (verdict/reset/brownout) va so lieu
 *     runtime (fps/rssi/heap).
 *
 * VI SAO OTA PHAI DEINIT CAMERA: ghi Flash trong khi DMA camera dang chay
 * lam sap cache/PSRAM tren board that; deinit truoc khi `esp_ota_begin` la
 * buoc bat buoc, khong phai toi uu.
 */

#include "cam_web.h"

#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "cam_health.h"
#include "cam_port_capture.h"
#include "cam_port_ocr.h"
#include "driver/gpio.h"
#include "esp_camera.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_ota_ops.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
#include "lwip/sockets.h"

#include "cam_boot_stage.h"

#include "cam_wifi.h"

static const char *TAG = "cam_web";

/* ---- Thong so stream --------------------------------------------------- */
#define DEFAULT_TARGET_FPS 8
#define DEFAULT_FRAME_SIZE FRAMESIZE_QVGA

static int s_target_fps = DEFAULT_TARGET_FPS;
static uint32_t s_frames_sent = 0;
static uint32_t s_drop_count = 0;
static float s_fps_actual = 0.0f;
static volatile bool s_ota_in_progress = false;
/** True khi server port 80 (web + OTA) da len. main.c dung de xac nhan OTA. */
static volatile bool s_web_started = false;
static volatile bool s_ocr_in_progress = false;

/* ---- Ring-buffer log de debug online ----------------------------------- */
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
    const int n = vsnprintf(line, sizeof(line), fmt, copy);
    va_end(copy);

    if (n > 0 && s_log_mux != NULL && xSemaphoreTake(s_log_mux, 0) == pdTRUE) {
        const size_t len = (size_t)(n >= (int)sizeof(line) ? (int)sizeof(line) - 1 : n);
        for (size_t i = 0; i < len; i++) {
            s_log_ring[s_log_head] = line[i];
            s_log_head = (s_log_head + 1) % LOG_RING_SIZE;
            if (s_log_len < LOG_RING_SIZE) {
                s_log_len++;
            }
        }
        xSemaphoreGive(s_log_mux);
    }

    if (s_orig_vprintf != NULL) {
        return s_orig_vprintf(fmt, args);
    }
    return vprintf(fmt, args);
}

void cam_web_init_log_hook(void) {
    if (s_log_mux == NULL) {
        s_log_mux = xSemaphoreCreateMutex();
        s_orig_vprintf = esp_log_set_vprintf(web_log_vprintf);
    }
}

bool cam_web_ota_in_progress(void) { return s_ota_in_progress; }

bool cam_web_started(void) { return s_web_started; }

/* ---- Embedded Web UI --------------------------------------------------- */
static const char INDEX_HTML[] =
    "<!DOCTYPE html><html lang='vi'><head><meta charset='utf-8'>"
    "<meta name='viewport' content='width=device-width,initial-scale=1'>"
    "<title>ESP32-CAM Edge AI — Stream, Debug &amp; OTA</title>"
    "<style>"
    "body{margin:0;font-family:system-ui,-apple-system,sans-serif;background:#0f172a;"
    "color:#e2e8f0;padding:16px}"
    ".wrap{max-width:860px;margin:0 auto}"
    "h1{font-size:19px;margin:0 0 12px;color:#38bdf8}"
    ".card{background:#1e293b;border:1px solid #334155;border-radius:12px;padding:14px;"
    "margin-bottom:14px}"
    "img{width:100%;max-height:460px;object-fit:contain;background:#020617;border-radius:8px;"
    "display:block}"
    ".row{display:flex;gap:8px;flex-wrap:wrap;margin-top:10px;align-items:center}"
    "button,a.btn,select{background:#0284c7;color:#fff;border:0;border-radius:8px;"
    "padding:8px 12px;font-size:13px;font-weight:600;cursor:pointer;text-decoration:none}"
    "select{background:#334155;border:1px solid #475569}"
    "button.sec{background:#475569}button.warn{background:#d97706}"
    "button:disabled{opacity:.5;cursor:not-allowed}"
    ".stats{display:grid;grid-template-columns:repeat(auto-fit,minmax(130px,1fr));gap:8px;"
    "margin-top:10px}"
    ".stat{background:#0f172a;border:1px solid #334155;border-radius:8px;padding:8px 10px;"
    "font-size:12px}"
    ".stat b{display:block;font-size:15px;color:#38bdf8;margin-top:2px}"
    "pre{background:#020617;color:#94a3b8;border:1px solid #334155;border-radius:8px;"
    "padding:10px;height:180px;overflow:auto;font-size:11px;line-height:1.4;margin:10px 0 0;"
    "white-space:pre-wrap}"
    "input[type=file]{color:#cbd5e1;margin-top:8px}"
    "progress{width:100%;height:12px;margin-top:10px;display:none}"
    ".msg{margin-top:6px;font-size:13px;color:#94a3b8}"
    "</style></head><body><div class='wrap'>"
    "<h1>ESP32-CAM Edge AI — Stream, Debug Online &amp; Wi-Fi OTA</h1>"
    "<div class='card'>"
    "<img id='stream' alt='Live Stream'>"
    "<div class='row'>"
    "<a class='btn' href='/capture' download='plate_sample.jpg'>Chup anh mau (.jpg)</a>"
    "<button onclick='runOcr()' id='ocrBtn'>Test OCR (SpotLPR-V3)</button>"
    "<button class='warn' onclick='toggleFlash()'>Flash (GPIO4)</button>"
    "<button class='sec' onclick='reloadStream()'>Tai lai stream</button>"
    "<select id='res' onchange='setCfg()'>"
    "<option value='qvga' selected>QVGA 320x240</option>"
    "<option value='hvga'>HVGA 480x320</option>"
    "<option value='vga'>VGA 640x480</option></select>"
    "<select id='fps' onchange='setCfg()'>"
    "<option value='5'>5 FPS</option><option value='8' selected>8 FPS</option>"
    "<option value='12'>12 FPS</option></select>"
    "</div><div class='msg' id='ocrRes'>OCR: san sang</div></div>"
    "<div class='card'><strong>Debug Online (khong can UART)</strong>"
    "<div class='stats'>"
    "<div class='stat'>FPS thuc te<b id='s_fps'>--</b></div>"
    "<div class='stat'>Wi-Fi RSSI<b id='s_rssi'>--</b></div>"
    "<div class='stat'>Free heap<b id='s_heap'>--</b></div>"
    "<div class='stat'>Free PSRAM<b id='s_psram'>--</b></div>"
    "<div class='stat'>Uptime<b id='s_up'>--</b></div>"
    "<div class='stat'>Frames / Drop<b id='s_cnt'>--</b></div>"
    "<div class='stat'>Verdict<b id='s_verdict'>--</b></div>"
    "<div class='stat'>Kenh Wi-Fi<b id='s_chan'>--</b></div>"
    "</div><pre id='logs'>Dang tai log...</pre></div>"
    "<div class='card'><strong>Cap nhat firmware qua Wi-Fi (OTA)</strong>"
    "<div class='msg'>Chon file <code>.bin</code> da build roi bam Nap firmware.</div>"
    "<input type='file' id='fw' accept='.bin'><br>"
    "<div class='row'><button id='otaBtn' onclick='uploadOta()'>Nap firmware (.bin)</button>"
    "</div><progress id='prog' max='100' value='0'></progress>"
    "<div class='msg' id='status'></div></div>"
    "</div><script>"
    "var flashOn=false;"
    "function streamUrl(){return location.protocol+'//'+location.hostname+':81/stream?t='"
    "+Date.now()}"
    "function reloadStream(){document.getElementById('stream').src=streamUrl()}"
    "reloadStream();"
    "function toggleFlash(){flashOn=!flashOn;fetch('/flash?on='+(flashOn?1:0))}"
    "function runOcr(){"
    "var b=document.getElementById('ocrBtn'),r=document.getElementById('ocrRes');"
    "b.disabled=true;r.textContent='Dang chay SpotLPR-V3 INT8 (2 pass, tam dung stream)...';"
    "fetch('/ocr').then(async x=>{if(!x.ok)throw new Error(await x.text());return x.json();})"
    ".then(d=>{b.disabled=false;"
    "r.textContent='Bien so: '+(d.plate||'--')+' | Conf: '+(d.confidence*100).toFixed(1)+'%'"
    "+' | Flash: '+(d.flash_used?'CO':'Khong')+' | S1: '+d.stage1_ms+'ms | S2: '+d.stage2_ms"
    "+'ms | Arena: '+Math.round(d.arena_used_bytes/1024)+'KB ('+d.arena_loc+')';"
    "setTimeout(reloadStream,300);"
    "}).catch(e=>{b.disabled=false;r.textContent='Loi OCR: '+e;});}"
    "function setCfg(){var r=document.getElementById('res').value,"
    "f=document.getElementById('fps').value;fetch('/config?size='+r+'&fps='+f)}"
    "function refreshDebug(){"
    "fetch('/health').then(r=>r.json()).then(d=>{"
    "document.getElementById('s_fps').textContent=d.fps_actual.toFixed(1);"
    "document.getElementById('s_rssi').textContent=d.rssi+' dBm';"
    "document.getElementById('s_heap').textContent=Math.round(d.free_heap/1024)+' KB';"
    "document.getElementById('s_psram').textContent=Math.round(d.free_psram/1024)+' KB';"
    "document.getElementById('s_up').textContent=d.uptime_sec+' s';"
    "document.getElementById('s_cnt').textContent=d.frames_sent+' / '+d.drop_count;"
    "document.getElementById('s_verdict').textContent=d.verdict;"
    "document.getElementById('s_chan').textContent=d.wifi_channel;"
    "}).catch(()=>{});"
    "fetch('/logs').then(r=>r.text()).then(t=>{"
    "var el=document.getElementById('logs');"
    "var atBot=el.scrollTop+el.clientHeight>=el.scrollHeight-20;"
    "el.textContent=t;if(atBot)el.scrollTop=el.scrollHeight;"
    "}).catch(()=>{});}"
    "setInterval(refreshDebug,2000);refreshDebug();"
    "function uploadOta(){"
    "var f=document.getElementById('fw').files[0];if(!f){alert('Chon file .bin truoc');return;}"
    "var btn=document.getElementById('otaBtn'),p=document.getElementById('prog'),"
    "s=document.getElementById('status');"
    "btn.disabled=true;p.style.display='block';p.value=0;"
    "s.textContent='Dang tai len '+f.size+' bytes...';"
    "var x=new XMLHttpRequest();x.open('POST','/ota',true);"
    "x.upload.onprogress=function(e){if(e.lengthComputable){"
    "var pct=Math.round(e.loaded*100/e.total);p.value=pct;s.textContent='Dang nap: '+pct+'%';}};"
    "x.onload=function(){btn.disabled=false;if(x.status===200){p.value=100;"
    "s.textContent='Thanh cong! Dang khoi dong lai...';setTimeout(reloadStream,5000);}"
    "else{s.textContent='Loi OTA: '+x.responseText;}};"
    "x.onerror=function(){btn.disabled=false;s.textContent='Mat ket noi trong luc nap OTA';};"
    "x.send(f);}"
    "</script></body></html>";

/* ---- Handlers ---------------------------------------------------------- */

static esp_err_t index_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, INDEX_HTML, HTTPD_RESP_USE_STRLEN);
}

static esp_err_t capture_handler(httpd_req_t *req) {
    if (s_ota_in_progress) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA in progress");
        return ESP_FAIL;
    }
    cam_frame_t *frame = NULL;
    if (!cam_port_capture_jpeg(false, &frame)) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }
    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Content-Disposition", "inline; filename=plate_sample.jpg");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    const esp_err_t res =
        httpd_resp_send(req, (const char *)cam_frame_data(frame), (ssize_t)cam_frame_size(frame));
    cam_port_capture_release(frame);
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
    cam_port_capture_set_flash(on != 0);
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, on != 0 ? "{\"flash\":true}" : "{\"flash\":false}");
}

static esp_err_t config_handler(httpd_req_t *req) {
    char q[64] = {0};
    if (httpd_req_get_url_query_str(req, q, sizeof(q)) == ESP_OK) {
        char val[16] = {0};
        if (httpd_query_key_value(q, "size", val, sizeof(val)) == ESP_OK) {
            int target = FRAMESIZE_QVGA;
            if (strcmp(val, "vga") == 0) {
                target = FRAMESIZE_VGA;
            } else if (strcmp(val, "hvga") == 0) {
                target = FRAMESIZE_HVGA;
            }
            if (!cam_port_capture_set_framesize(target)) {
                ESP_LOGW(TAG, "khong doi duoc do phan giai -> %s", val);
            }
        }
        if (httpd_query_key_value(q, "fps", val, sizeof(val)) == ESP_OK) {
            const int fps = atoi(val);
            if (fps >= 1 && fps <= 20) {
                s_target_fps = fps;
                ESP_LOGI(TAG, "target FPS -> %d", s_target_fps);
            }
        }
    }
    httpd_resp_set_type(req, "application/json");
    return httpd_resp_sendstr(req, "{\"ok\":true}");
}

/**
 * Trang thai OTA cua partition dang chay, doc truc tiep tu esp_ota:
 *   "valid"          — ban da duoc xac nhan (hoac nap tay qua esptool)
 *   "pending_verify" — vua OTA, bootloader dang cho xac nhan
 *   "invalid"/"aborted"/"undefined" — slot khong dung duoc
 * Dua vao `/health` de kiem chung bang HTTP thay vi phai doc UART.
 */
static const char *ota_state_name(void) {
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (running == NULL) {
        return "no_partition";
    }
    esp_ota_img_states_t st;
    if (esp_ota_get_state_partition(running, &st) != ESP_OK) {
        return "unknown";
    }
    switch (st) {
        case ESP_OTA_IMG_VALID: return "valid";
        case ESP_OTA_IMG_PENDING_VERIFY: return "pending_verify";
        case ESP_OTA_IMG_INVALID: return "invalid";
        case ESP_OTA_IMG_ABORTED: return "aborted";
        case ESP_OTA_IMG_NEW: return "new";
        case ESP_OTA_IMG_UNDEFINED: return "undefined";
        default: return "other";
    }
}

static esp_err_t health_handler(httpd_req_t *req) {    cam_health_t h;
    memset(&h, 0, sizeof(h));
    h.reset_reason = (cam_reset_reason_t)esp_reset_reason();
#if CONFIG_SPIRAM
    h.psram_bytes = (uint32_t)heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    h.psram_free_bytes = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    h.psram_state = h.psram_bytes > 0 ? CAM_PSRAM_PRESENT : CAM_PSRAM_ABSENT;
#else
    h.psram_state = CAM_PSRAM_UNKNOWN_DISABLED;
#endif
    h.free_heap = (uint32_t)esp_get_free_heap_size();
    h.min_free_heap = (uint32_t)esp_get_minimum_free_heap_size();
    h.uptime_sec = (uint32_t)(esp_timer_get_time() / 1000000LL);
    h.frames_captured = s_frames_sent;
    h.frames_failed = s_drop_count;
    h.chip_temp_valid = false;

    char json[704];
    const int n = snprintf(
        json, sizeof(json),
        "{\"ip\":\"%s\",\"mdns\":\"spot-cam.local\",\"uptime_sec\":%lu,\"rssi\":%d,"
        "\"free_heap\":%lu,\"min_free_heap\":%lu,"
        "\"free_psram\":%lu,\"target_fps\":%d,\"fps_actual\":%.2f,"
        "\"frames_sent\":%lu,\"drop_count\":%lu,\"wifi_channel\":%u,\"wifi_mode\":\"%s\","
        "\"ocr_engine\":\"spotlpr_v3_int8\",\"ota_in_progress\":%s,\"ota_state\":\"%s\","
        "\"boot_stage\":%lu,\"prev_boot_stage\":%lu,"
        "\"verdict\":\"%s\",\"reset\":\"%s\",\"brownout_count\":%u,\"psram\":\"%s\"}",
        cam_wifi_ip(), (unsigned long)h.uptime_sec, (int)cam_wifi_rssi(), (unsigned long)h.free_heap,
        (unsigned long)h.min_free_heap, (unsigned long)h.psram_free_bytes, s_target_fps,
        (double)s_fps_actual, (unsigned long)s_frames_sent, (unsigned long)s_drop_count,
        (unsigned)cam_wifi_channel(),
        cam_wifi_mode() == CAM_WIFI_MODE_STA       ? "sta"
        : cam_wifi_mode() == CAM_WIFI_MODE_APSTA   ? "apsta"
                                                   : "none",
        s_ota_in_progress ? "true" : "false", ota_state_name(),
        (unsigned long)cam_boot_stage_read(), (unsigned long)cam_boot_stage_prev(),
        cam_health_verdict(&h),
        cam_reset_reason_name(h.reset_reason), (unsigned)h.brownout_count,
        h.psram_state == CAM_PSRAM_PRESENT ? "present"
        : h.psram_state == CAM_PSRAM_ABSENT ? "absent"
                                            : "unknown_disabled");
    if (n < 0 || (size_t)n >= sizeof(json)) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    return httpd_resp_send(req, json, (ssize_t)n);
}

static esp_err_t logs_handler(httpd_req_t *req) {
    char *out = malloc(LOG_RING_SIZE + 1);
    if (out == NULL) {
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    size_t len = 0;
    if (s_log_mux != NULL && xSemaphoreTake(s_log_mux, pdMS_TO_TICKS(100)) == pdTRUE) {
        len = s_log_len;
        const size_t start = (s_log_head + LOG_RING_SIZE - len) % LOG_RING_SIZE;
        for (size_t i = 0; i < len; i++) {
            out[i] = s_log_ring[(start + i) % LOG_RING_SIZE];
        }
        xSemaphoreGive(s_log_mux);
    }
    out[len] = '\0';

    httpd_resp_set_type(req, "text/plain; charset=utf-8");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    const esp_err_t res = httpd_resp_send(req, out, (ssize_t)len);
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

    ESP_LOGI(TAG, "OTA bat dau (%d bytes): dung stream & camera DMA...", req->content_len);
    s_ota_in_progress = true;
    vTaskDelay(pdMS_TO_TICKS(150));
    cam_port_capture_deinit();

    const esp_partition_t *update_part = esp_ota_get_next_update_partition(NULL);
    if (update_part == NULL) {
        s_ota_in_progress = false;
        (void)cam_port_capture_reinit();
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "No OTA partition");
        return ESP_FAIL;
    }

    esp_ota_handle_t ota_handle = 0;
    if (esp_ota_begin(update_part, OTA_WITH_SEQUENTIAL_WRITES, &ota_handle) != ESP_OK) {
        s_ota_in_progress = false;
        (void)cam_port_capture_reinit();
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA begin failed");
        return ESP_FAIL;
    }

    char *buf = malloc(4096);
    if (buf == NULL) {
        esp_ota_abort(ota_handle);
        s_ota_in_progress = false;
        (void)cam_port_capture_reinit();
        httpd_resp_send_500(req);
        return ESP_FAIL;
    }

    int remaining = req->content_len;
    bool ok = true;
    int chunks = 0;
    while (remaining > 0) {
        const int to_read = remaining > 4096 ? 4096 : remaining;
        const int n = httpd_req_recv(req, buf, to_read);
        if (n <= 0) {
            if (n == HTTPD_SOCK_ERR_TIMEOUT) {
                continue;
            }
            ok = false;
            break;
        }
        if (esp_ota_write(ota_handle, buf, (size_t)n) != ESP_OK) {
            ok = false;
            break;
        }
        remaining -= n;
        if ((++chunks & 0x07) == 0) {
            vTaskDelay(1); /* nhuong RTOS idle/WDT trong luc ghi flash */
        }
    }
    free(buf);

    if (!ok) {
        esp_ota_abort(ota_handle);
        s_ota_in_progress = false;
        (void)cam_port_capture_reinit();
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA write failed");
        return ESP_FAIL;
    }

    if (esp_ota_end(ota_handle) != ESP_OK) {
        s_ota_in_progress = false;
        (void)cam_port_capture_reinit();
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Invalid firmware image");
        return ESP_FAIL;
    }

    if (esp_ota_set_boot_partition(update_part) != ESP_OK) {
        s_ota_in_progress = false;
        (void)cam_port_capture_reinit();
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "Set boot partition failed");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "OTA thanh cong (%d bytes) -> khoi dong lai", req->content_len);
    httpd_resp_sendstr(req, "OK");
    xTaskCreatePinnedToCore(reboot_task, "ota_reboot", 2048, NULL, 5, NULL, 0);
    return ESP_OK;
}

static esp_err_t ocr_handler(httpd_req_t *req) {
    if (s_ota_in_progress) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "OTA in progress");
        return ESP_FAIL;
    }

    /* Tam dung MJPEG stream de nhuong DRAM noi & DMA cho TFLite Micro. */
    s_ocr_in_progress = true;
    vTaskDelay(pdMS_TO_TICKS(120));

    cam_ocr_result_t res = {0};
    char reason[48] = {0};
    const bool ok = cam_port_ocr_capture(&res, reason, sizeof(reason));
    s_ocr_in_progress = false;

    if (!ok) {
        char err[96];
        (void)snprintf(err, sizeof(err), "OCR failed: %s", reason[0] != '\0' ? reason : "unknown");
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, err);
        return ESP_FAIL;
    }

    char json[416];
    (void)snprintf(json, sizeof(json),
                   "{\"plate\":\"%s\",\"confidence\":%.4f,\"flash_used\":%s,"
                   "\"is_two_line\":%s,\"roi\":[%d,%d,%d,%d],\"stage1_ms\":%lu,"
                   "\"stage2_ms\":%lu,\"arena_used_bytes\":%lu,\"arena_loc\":\"%s\","
                   "\"free_dram\":%lu,\"free_dram_min\":%lu}",
                   res.plate, (double)res.confidence, res.flash_used ? "true" : "false",
                   res.is_two_line ? "true" : "false", res.roi.x0, res.roi.y0, res.roi.x1,
                   res.roi.y1, (unsigned long)res.stage1_ms, (unsigned long)res.stage2_ms,
                   (unsigned long)res.arena_used_bytes,
                   res.arena_in_dram ? "INTERNAL_DRAM" : "PSRAM", (unsigned long)res.free_dram_after,
                   (unsigned long)res.free_dram_min);
    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");
    return httpd_resp_sendstr(req, json);
}

/* ---- MJPEG stream ------------------------------------------------------ */
#define STREAM_BOUNDARY "123456789000000000000987654321"
static const char *STREAM_CONTENT_TYPE = "multipart/x-mixed-replace;boundary=" STREAM_BOUNDARY;
static const char *STREAM_BOUNDARY_HDR = "\r\n--" STREAM_BOUNDARY "\r\n";
static const char *STREAM_PART_HDR = "Content-Type: image/jpeg\r\nContent-Length: %u\r\n\r\n";

static esp_err_t stream_handler(httpd_req_t *req) {
    char part_buf[128];
    const int sockfd = httpd_req_to_sockfd(req);
    const int nodelay = 1;
    (void)setsockopt(sockfd, IPPROTO_TCP, TCP_NODELAY, &nodelay, sizeof(nodelay));

    httpd_resp_set_type(req, STREAM_CONTENT_TYPE);
    httpd_resp_set_hdr(req, "Access-Control-Allow-Origin", "*");

    esp_err_t res = ESP_OK;
    int64_t win_start = esp_timer_get_time();
    uint32_t win_frames = 0;

    while (res == ESP_OK && !s_ota_in_progress && !s_ocr_in_progress) {
        const int64_t t0 = esp_timer_get_time();
        cam_frame_t *frame = NULL;
        if (!cam_port_capture_jpeg(false, &frame)) {
            s_drop_count++;
            vTaskDelay(pdMS_TO_TICKS(50));
            continue;
        }

        const uint8_t *data = cam_frame_data(frame);
        const size_t len = cam_frame_size(frame);

        res = httpd_resp_send_chunk(req, STREAM_BOUNDARY_HDR, strlen(STREAM_BOUNDARY_HDR));
        if (res == ESP_OK) {
            const int hlen = snprintf(part_buf, sizeof(part_buf), STREAM_PART_HDR, (unsigned)len);
            res = httpd_resp_send_chunk(req, part_buf, (ssize_t)hlen);
        }
        if (res == ESP_OK) {
            res = httpd_resp_send_chunk(req, (const char *)data, (ssize_t)len);
        }
        cam_port_capture_release(frame);

        if (res == ESP_OK) {
            s_frames_sent++;
            win_frames++;
            const int64_t now = esp_timer_get_time();
            if ((now - win_start) >= 2000000LL) {
                s_fps_actual = (float)win_frames * 1000000.0f / (float)(now - win_start);
                win_start = now;
                win_frames = 0;
            }
            const int min_period_ms = 1000 / (s_target_fps > 0 ? s_target_fps : DEFAULT_TARGET_FPS);
            const int elapsed_ms = (int)((now - t0) / 1000LL);
            const int delay_ms = min_period_ms - elapsed_ms;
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
    web_cfg.stack_size = 14336; /* du stack cho TFLite Micro + Stage-1 OCR + OTA */
    web_cfg.max_uri_handlers = 12;
    web_cfg.core_id = 0; /* ghim Web/OTA chung Core 0 voi Wi-Fi/lwIP */
    web_cfg.lru_purge_enable = true;
    web_cfg.max_open_sockets = 7;
    web_cfg.recv_wait_timeout = 15;
    web_cfg.send_wait_timeout = 15;

    if (httpd_start(&web_srv, &web_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "khong mo duoc web server port 80");
        return false;
    }
    s_web_started = true;

    static const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = index_handler, .user_ctx = NULL},
        {.uri = "/capture", .method = HTTP_GET, .handler = capture_handler, .user_ctx = NULL},
        {.uri = "/flash", .method = HTTP_GET, .handler = flash_handler, .user_ctx = NULL},
        {.uri = "/config", .method = HTTP_GET, .handler = config_handler, .user_ctx = NULL},
        {.uri = "/health", .method = HTTP_GET, .handler = health_handler, .user_ctx = NULL},
        {.uri = "/logs", .method = HTTP_GET, .handler = logs_handler, .user_ctx = NULL},
        {.uri = "/ocr", .method = HTTP_GET, .handler = ocr_handler, .user_ctx = NULL},
        {.uri = "/ota", .method = HTTP_POST, .handler = ota_handler, .user_ctx = NULL},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        const esp_err_t err = httpd_register_uri_handler(web_srv, &uris[i]);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "dang ky %s that bai: %s", uris[i].uri, esp_err_to_name(err));
            httpd_stop(web_srv);
            return false;
        }
    }

    httpd_handle_t stream_srv = NULL;
    httpd_config_t stream_cfg = HTTPD_DEFAULT_CONFIG();
    stream_cfg.server_port = 81;
    stream_cfg.ctrl_port = 32769;
    stream_cfg.stack_size = 6144;
    stream_cfg.core_id = 1; /* ghim MJPEG stream len Core 1 cung Camera DMA */
    stream_cfg.lru_purge_enable = true;
    stream_cfg.max_open_sockets = 3;
    stream_cfg.send_wait_timeout = 3;
    stream_cfg.recv_wait_timeout = 3;

    if (httpd_start(&stream_srv, &stream_cfg) != ESP_OK) {
        ESP_LOGW(TAG, "khong mo duoc stream server port 81 (van co web/OTA)");
        return true;
    }

    static const httpd_uri_t u_stream = {
        .uri = "/stream", .method = HTTP_GET, .handler = stream_handler, .user_ctx = NULL};
    (void)httpd_register_uri_handler(stream_srv, &u_stream);

    ESP_LOGI(TAG, "Web UI + Debug Online (80) + MJPEG Stream (81) san sang");
    return true;
}
