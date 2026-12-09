/**
 * @file cam_port_bench.c
 * @brief Wi-Fi AP + HTTP server de kiem tra ESP32-CAM mot minh.
 *
 * Ba duong, dung ba cau hoi khong the tra loi bang tai lieu:
 *   GET /health           -> JSON: reset reason, PSRAM, heap (cam_health.c)
 *   GET /capture?flash=N  -> anh JPEG that tu OV2640
 *   GET /                 -> trang HTML co nut, de bam tren dien thoai
 *
 * Trang HTML co y de don gian (khong build step, khong framework). Muc dich
 * la kiem tra phan cung, khong phai san pham.
 *
 * CAI DAT: esp_wifi o che do AP, khong can router. Nho vay bench chay duoc o
 * bat ky dau, va tat duoc bang menuconfig khi lap vao he thong that.
 */

#include "cam_port_bench.h"

#include <string.h>

#include "cam_health.h"
#include "cam_port_capture.h"
#include "esp_heap_caps.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_system.h"
#include "esp_timer.h"
#include "esp_wifi.h"
#include "sdkconfig.h"

static const char *TAG = "cam_bench";

static httpd_handle_t s_server;
static bool s_active;

/* ---------------------------------------------------------------------- */
/* Trang HTML                                                              */
/* ---------------------------------------------------------------------- */

static const char INDEX_HTML[] =
    "<!doctype html><html><head><meta charset=utf-8>"
    "<meta name=viewport content='width=device-width,initial-scale=1'>"
    "<title>ESP32-CAM bench</title><style>"
    "body{font-family:system-ui,sans-serif;margin:0;padding:16px;background:#111;color:#eee}"
    "h1{font-size:1.1rem;margin:0 0 12px}"
    "img{width:100%;max-width:640px;border-radius:8px;background:#000;display:block}"
    "button{font-size:1rem;padding:12px 18px;margin:8px 8px 8px 0;border-radius:8px;"
    "border:0;background:#2d7ff9;color:#fff}"
    "button.alt{background:#444}"
    "pre{background:#000;padding:12px;border-radius:8px;overflow:auto;font-size:.8rem}"
    ".k{color:#8ad}.w{color:#fc6}"
    "</style></head><body>"
    "<h1>ESP32-CAM bench</h1>"
    "<div><button onclick=\"shot(0)\">Chup (khong flash)</button>"
    "<button class=alt onclick=\"shot(1)\">Chup (flash)</button>"
    "<button class=alt onclick=health()>Suc khoe</button></div>"
    "<p id=meta></p><img id=img alt='chua chup'>"
    "<pre id=health>Bam \"Suc khoe\" de doc.</pre>"
    "<script>"
    "const img=document.getElementById('img'),meta=document.getElementById('meta');"
    "function shot(flash){const t=performance.now();"
    "img.src='/capture?flash='+flash+'&t='+Date.now();"
    "img.onload=()=>{meta.textContent='khung '+(img.naturalWidth||'?')+'x'"
    "+(img.naturalHeight||'?')+', '+(performance.now()-t).toFixed(0)+' ms';};"
    "img.onerror=()=>{meta.textContent='chup that bai (xem log serial)';};}"
    "async function health(){try{const r=await fetch('/health');"
    "const j=await r.json();document.getElementById('health').textContent="
    "JSON.stringify(j,null,2);}catch(e){"
    "document.getElementById('health').textContent='loi: '+e;}}"
    "</script></body></html>";

/* ---------------------------------------------------------------------- */
/* /health                                                                 */
/* ---------------------------------------------------------------------- */

void cam_port_bench_fill_health(cam_health_t *h, uint32_t frames_ok, uint32_t frames_fail,
                                uint32_t uptime_sec) {
    if (h == NULL) {
        return;
    }
    memset(h, 0, sizeof(*h));

    /* ep kieu truc tiep: cam_reset_reason_t co y giu dung gia tri ESP-IDF. */
    h->reset_reason = (cam_reset_reason_t)esp_reset_reason();

    /*
     * Ba trang thai chu khong phai bool: neu build nay khong bat
     * CONFIG_SPIRAM thi heap_caps_get_total_size(MALLOC_CAP_SPIRAM) luon tra
     * 0, va bao "board khong co PSRAM" khi chua he kiem tra la tra loi sai —
     * dung cau hoi ma che do bench sinh ra de tra loi.
     */
#if CONFIG_SPIRAM
    h->psram_bytes = (uint32_t)heap_caps_get_total_size(MALLOC_CAP_SPIRAM);
    h->psram_free_bytes = (uint32_t)heap_caps_get_free_size(MALLOC_CAP_SPIRAM);
    h->psram_state = h->psram_bytes > 0 ? CAM_PSRAM_PRESENT : CAM_PSRAM_ABSENT;
#else
    h->psram_bytes = 0;
    h->psram_free_bytes = 0;
    h->psram_state = CAM_PSRAM_UNKNOWN_DISABLED;
#endif

    h->free_heap = (uint32_t)esp_get_free_heap_size();
    h->min_free_heap = (uint32_t)esp_get_minimum_free_heap_size();
    h->frames_captured = frames_ok;
    h->frames_failed = frames_fail;
    h->uptime_sec = uptime_sec;

    /*
     * ESP32 classic khong co cam bien nhiet do. Ghi ro la khong co thay vi
     * de 0.0, vi 0 do C la mot gia tri that va se danh lua nguoi doc.
     */
    h->chip_temp_valid = false;
    h->chip_temp_c = 0.0f;
}

static esp_err_t health_handler(httpd_req_t *req) {
    /*
     * Khong co dem khung that o day: bench khong biet app_cam da chup bao
     * nhieu. Doc tu NVS/RTC la viec cua app; o che do bench con so nay chi
     * de tham khao nen lay tam 0 va ghi ro trong JSON.
     */
    cam_health_t h;
    cam_port_bench_fill_health(&h, 0, 0, (uint32_t)(esp_timer_get_time() / 1000000));

    char buf[512];
    size_t n = cam_health_build_json(&h, buf, sizeof(buf));
    if (n == 0) {
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "health json overflow");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "application/json");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    return httpd_resp_send(req, buf, (ssize_t)n);
}

/* ---------------------------------------------------------------------- */
/* /capture                                                                */
/* ---------------------------------------------------------------------- */

/** Doc tham so `flash=0|1` tu query string. Mac dinh 0. */
static bool parse_flash_param(httpd_req_t *req) {
    char query[64];
    char value[8];
    if (httpd_req_get_url_query_len(req) == 0) {
        return false;
    }
    if (httpd_req_get_url_query_str(req, query, sizeof(query)) != ESP_OK) {
        return false;
    }
    if (httpd_query_key_value(query, "flash", value, sizeof(value)) != ESP_OK) {
        return false;
    }
    return value[0] == '1';
}

static esp_err_t capture_handler(httpd_req_t *req) {
    const bool flash = parse_flash_param(req);

    cam_frame_t *frame = NULL;
    if (!cam_port_capture_jpeg(flash, &frame)) {
        /*
         * 503 chu khong phai 200 kem anh rong: trang bench phan biet duoc
         * "khong chup duoc" voi "chup duoc nhung anh den". Enum
         * `httpd_err_code_t` cua IDF khong co ma 503, nen phai tu dat status
         * thay vi dung httpd_resp_send_err.
         */
        ESP_LOGW(TAG, "chup that bai (flash=%d)", flash ? 1 : 0);
        httpd_resp_set_status(req, "503 Service Unavailable");
        httpd_resp_set_type(req, "text/plain");
        httpd_resp_send(req, "capture failed", HTTPD_RESP_USE_STRLEN);
        /* Da gui phan hoi dung: tra ESP_OK de httpd khong log loi lan hai. */
        return ESP_OK;
    }

    const uint8_t *data = cam_frame_data(frame);
    const size_t len = cam_frame_size(frame);
    if (data == NULL || len == 0) {
        cam_port_capture_release(frame);
        httpd_resp_send_err(req, HTTPD_500_INTERNAL_SERVER_ERROR, "empty frame");
        return ESP_FAIL;
    }

    httpd_resp_set_type(req, "image/jpeg");
    httpd_resp_set_hdr(req, "Cache-Control", "no-store");
    esp_err_t err = httpd_resp_send(req, (const char *)data, (ssize_t)len);

    /* Tra khung SAU khi da gui: len van dung trong luc send. */
    cam_port_capture_release(frame);

    if (err != ESP_OK) {
        ESP_LOGW(TAG, "gui anh that bai: %s", esp_err_to_name(err));
    } else {
        ESP_LOGI(TAG, "gui anh %u byte (flash=%d)", (unsigned)len, flash ? 1 : 0);
    }
    return err;
}

static esp_err_t index_handler(httpd_req_t *req) {
    httpd_resp_set_type(req, "text/html; charset=utf-8");
    return httpd_resp_send(req, INDEX_HTML, (ssize_t)(sizeof(INDEX_HTML) - 1));
}

/* ---------------------------------------------------------------------- */
/* Khoi dong                                                               */
/* ---------------------------------------------------------------------- */

static bool start_wifi_ap(void) {
    esp_netif_create_default_wifi_ap();

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    if (esp_wifi_init(&init_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_init that bai");
        return false;
    }

    wifi_config_t ap = {0};
    (void)snprintf((char *)ap.ap.ssid, sizeof(ap.ap.ssid), "%s", CONFIG_CAM_BENCH_SSID);
    ap.ap.ssid_len = (uint8_t)strlen(CONFIG_CAM_BENCH_SSID);
    (void)snprintf((char *)ap.ap.password, sizeof(ap.ap.password), "%s",
                   CONFIG_CAM_BENCH_PASSWORD);
    ap.ap.channel = (uint8_t)CONFIG_CAM_BENCH_CHANNEL;
    ap.ap.max_connection = 2;
    ap.ap.authmode = strlen(CONFIG_CAM_BENCH_PASSWORD) >= 8 ? WIFI_AUTH_WPA2_PSK
                                                            : WIFI_AUTH_OPEN;

    if (esp_wifi_set_mode(WIFI_MODE_AP) != ESP_OK ||
        esp_wifi_set_config(WIFI_IF_AP, &ap) != ESP_OK || esp_wifi_start() != ESP_OK) {
        ESP_LOGE(TAG, "khong bat duoc AP");
        return false;
    }

    /*
     * Ha cong suat phat: day la bench cam tay, khong phai AP that, va TX manh
     * lam tang nguy co brownout tren board cap qua USB.
     */
    (void)esp_wifi_set_max_tx_power(52); /* 13 dBm */

    ESP_LOGI(TAG, "AP \"%s\" tren kenh %d, vao http://192.168.4.1/", CONFIG_CAM_BENCH_SSID,
             CONFIG_CAM_BENCH_CHANNEL);
    return true;
}

bool cam_port_bench_start(void) {
    if (s_active) {
        return true;
    }
    if (!start_wifi_ap()) {
        return false;
    }

    httpd_config_t cfg = HTTPD_DEFAULT_CONFIG();
    cfg.server_port = 80;
    cfg.lru_purge_enable = true;
    /* Anh JPEG di qua server nay; stack mac dinh 4 KB la du nhung de rong ra. */
    cfg.stack_size = 8192;
    cfg.max_uri_handlers = 6;

    if (httpd_start(&s_server, &cfg) != ESP_OK) {
        ESP_LOGE(TAG, "httpd_start that bai");
        esp_wifi_stop();
        return false;
    }

    const httpd_uri_t uris[] = {
        {.uri = "/", .method = HTTP_GET, .handler = index_handler, .user_ctx = NULL},
        {.uri = "/health", .method = HTTP_GET, .handler = health_handler, .user_ctx = NULL},
        {.uri = "/capture", .method = HTTP_GET, .handler = capture_handler, .user_ctx = NULL},
    };
    for (size_t i = 0; i < sizeof(uris) / sizeof(uris[0]); i++) {
        esp_err_t err = httpd_register_uri_handler(s_server, &uris[i]);
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "dang ky %s that bai: %s", uris[i].uri, esp_err_to_name(err));
            httpd_stop(s_server);
            s_server = NULL;
            esp_wifi_stop();
            return false;
        }
    }

    s_active = true;
    return true;
}

void cam_port_bench_stop(void) {
    if (s_server != NULL) {
        httpd_stop(s_server);
        s_server = NULL;
    }
    esp_wifi_stop();
    s_active = false;
}

bool cam_port_bench_active(void) { return s_active; }
