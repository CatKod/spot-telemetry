/**
 * @file wifi_mgr.c
 * @brief Lop ESP-IDF cho `wifi_select`: thu 2 mang, ghi NVS `last_idx`, SoftAP.
 *
 * MOT nguoi quan ly radio: file nay la noi DUY NHAT goi `esp_wifi_init()` va
 * `esp_wifi_set_mode()`. `cam_link.c` / `port_link_cam.c` chi DOC kenh hien tai
 * roi moi `esp_now_init()`.
 *
 * VI SAO `last_idx` CHU KHONG PHAI SSID nam trong NVS: SSID co the la "." (mot
 * ky tu) hoac chua ky tu khong in duoc; luu so thu tu slot la kieu duy nhat
 * khong bao gio bi parse sai, va no khop 1-1 voi danh sach trong
 * `wifi_secrets.local.h`. Doi danh sach mang thi chi can doi compile-time.
 */

#include "wifi_mgr.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "wifi_select.h"
#include "wifi_secrets.h"

static const char *TAG = "wifi_mgr";

#define WIFI_GOT_IP_BIT BIT0
#define WIFI_FAILED_BIT BIT1

static wifi_mgr_mode_t s_mode = WIFI_MGR_MODE_NONE;
static int s_slot = -1;
static char s_ssid[33];
static char s_ip[20];
static EventGroupHandle_t s_ev;
static bool s_sta_up;

/* ---- NVS: doc/ghi last_idx --------------------------------------------- */

static int nvs_read_last_idx(void) {
    nvs_handle_t h;
    if (nvs_open(WIFI_SELECT_NVS_NAMESPACE, NVS_READONLY, &h) != ESP_OK) {
        /* Lan boot dau: chua co namespace. */
        return 0;
    }
    uint8_t idx = 0;
    uint8_t raw = 0;
    esp_err_t err = nvs_get_u8(h, WIFI_SELECT_NVS_KEY, &idx);
    if (err != ESP_OK) {
        /* Thu kieu u32 phong khi firmware cu ghi bang nvs_set_u32. */
        uint32_t wide = 0;
        if (nvs_get_u32(h, WIFI_SELECT_NVS_KEY, &wide) == ESP_OK) {
            if (wide <= 255) {
                raw = (uint8_t)wide;
            }
        }
    } else {
        raw = idx;
    }
    nvs_close(h);
    return (int)raw;
}

static void nvs_write_last_idx(int idx) {
    nvs_handle_t h;
    if (nvs_open(WIFI_SELECT_NVS_NAMESPACE, NVS_READWRITE, &h) != ESP_OK) {
        ESP_LOGW(TAG, "khong mo duoc namespace '%s' de ghi last_idx",
                 WIFI_SELECT_NVS_NAMESPACE);
        return;
    }
    const esp_err_t err = nvs_set_u8(h, WIFI_SELECT_NVS_KEY, (uint8_t)idx);
    if (err == ESP_OK) {
        (void)nvs_commit(h);
        ESP_LOGI(TAG, "ghi NVS %s/%s = %d (mang vua ket noi duoc)",
                 WIFI_SELECT_NVS_NAMESPACE, WIFI_SELECT_NVS_KEY, idx);
    } else {
        ESP_LOGW(TAG, "nvs_set_u8(last_idx) loi: %s", esp_err_to_name(err));
    }
    nvs_close(h);
}

/* ---- Event handler: chi bao qua EventGroup, KHONG tu goi esp_wifi_connect */

static void wifi_evh(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        /*
         * KHONG goi `esp_wifi_connect()` o day.
         *
         * Su kien nay ban ra ngay sau `esp_wifi_start()`, tuc la TRUOC khi
         * `try_slot()` kip goi `esp_wifi_set_config()`. Goi connect truoc khi
         * set config lam Wi-Fi buoc vao trang thai "dang ket noi" va moi
         * `esp_wifi_set_config` sau do bi tu choi bang ESP_ERR_WIFI_STATE —
         * do that: ca hai slot deu bao "esp_wifi_set_config loi" trong 20 ms
         * va thiet bi rot thang vao SoftAP du Wi-Fi hoan toan binh thuong.
         *
         * Viec connect do `try_slot()` chu dong dieu khien: config roi connect,
         * tung slot mot, co timeout rieng.
         */
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        /*
         * KHONG retry o day: `wifi_mgr_start` dang cho trong
         * `xEventGroupWaitBits` voi timeout cua tung slot. Retry tu event
         * handler se lam lan thu "thanh cong" tren mot mang sai, va state
         * machine khong con biet minh dang thu slot nao.
         *
         * Che do APSTA (SoftAP da bat) thi KHAC: luc do ta muon STA tu ket
         * noi lai khi router tro lai.
         */
        s_sta_up = false;
        if (s_mode == WIFI_MGR_MODE_APSTA || s_mode == WIFI_MGR_MODE_STA) {
            /* Da qua buoc chon slot: tu ket noi lai neu router mat song tam thoi. */
            (void)esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_ev, WIFI_FAILED_BIT);
        }
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *ev = (const ip_event_got_ip_t *)data;
        (void)snprintf(s_ip, sizeof(s_ip), IPSTR, IP2STR(&ev->ip_info.ip));
        wifi_ap_record_t ap = {0};
        if (esp_wifi_sta_get_ap_info(&ap) == ESP_OK) {
            (void)snprintf(s_ssid, sizeof(s_ssid), "%s", (const char *)ap.ssid);
        }
        s_sta_up = true;
        xEventGroupSetBits(s_ev, WIFI_GOT_IP_BIT);
    }
}

/* ---- SoftAP ------------------------------------------------------------ */

static bool start_softap(const char *ssid, const char *pass, bool keep_sta) {
    esp_netif_create_default_wifi_ap();

    wifi_config_t ap_cfg;
    (void)memset(&ap_cfg, 0, sizeof(ap_cfg));
    (void)snprintf((char *)ap_cfg.ap.ssid, sizeof(ap_cfg.ap.ssid), "%s", ssid);
    ap_cfg.ap.ssid_len = (uint8_t)strlen((const char *)ap_cfg.ap.ssid);
    (void)snprintf((char *)ap_cfg.ap.password, sizeof(ap_cfg.ap.password), "%s", pass);
    ap_cfg.ap.channel = 1;
    ap_cfg.ap.max_connection = 4;
    ap_cfg.ap.authmode = strlen(pass) >= 8 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

    const wifi_mode_t mode = keep_sta ? WIFI_MODE_APSTA : WIFI_MODE_AP;
    if (esp_wifi_set_mode(mode) != ESP_OK || esp_wifi_set_config(WIFI_IF_AP, &ap_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "khong bat duoc SoftAP '%s'", ssid);
        return false;
    }
    /* AP vua set_mode xong thi phai start lai de ap dung. */
    if (esp_wifi_start() != ESP_OK) {
        ESP_LOGE(TAG, "esp_wifi_start (SoftAP) loi");
        return false;
    }
    (void)snprintf(s_ip, sizeof(s_ip), "192.168.4.1");
    s_mode = WIFI_MGR_MODE_APSTA;
    ESP_LOGW(TAG, "SoftAP '%s' IP=192.168.4.1 (STA %s)", ssid,
             keep_sta ? "van chay de ESP-NOW tu phuc hoi" : "tat");
    return true;
}

/* ---- Chon mang --------------------------------------------------------- */

static bool try_slot(const wifi_select_ap_t *ap, int timeout_ms) {
    wifi_config_t cfg;
    (void)memset(&cfg, 0, sizeof(cfg));
    /*
     * `memcpy` chu khong `snprintf("%s")`: SSID "." chi 1 byte nhung
     * `ssid_len` phai la 1. `strlen` o day an toan vi `wifi_select` da bao
     * dam NUL-terminated va do dai <= 32.
     */
    const size_t ssid_len = strlen(ap->ssid);
    (void)memcpy(cfg.sta.ssid, ap->ssid, ssid_len);
    const size_t pass_len = strlen(ap->pass);
    (void)memcpy(cfg.sta.password, ap->pass, pass_len);
    cfg.sta.threshold.authmode = pass_len > 0 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
    /*
     * KHONG dat scan_method/sort_method: voi WIFI_ALL_CHANNEL_SCAN, mot so
     * ban IDF tu choi config khi radio dang o trang thai trung gian. Mac dinh
     * (fast scan) du dung cho 2 AP noi bo va nhanh hon ~1-2 s moi slot.
     */

    (void)xEventGroupClearBits(s_ev, WIFI_GOT_IP_BIT | WIFI_FAILED_BIT);

    /*
     * Thu set_config 2 lan: lan dau hop le khi radio CHUA start (slot dau
     * tien); neu radio da start (slot thu 2) thi phai disconnect truoc, vi
     * IDF tu choi doi config khi dang ket noi.
     */
    esp_err_t cfg_err = esp_wifi_set_config(WIFI_IF_STA, &cfg);
    if (cfg_err != ESP_OK) {
        (void)esp_wifi_disconnect();
        vTaskDelay(pdMS_TO_TICKS(50));
        cfg_err = esp_wifi_set_config(WIFI_IF_STA, &cfg);
    }
    if (cfg_err != ESP_OK) {
        ESP_LOGW(TAG, "esp_wifi_set_config loi cho '%s': %s", ap->ssid,
                 esp_err_to_name(cfg_err));
        return false;
    }

    ESP_LOGI(TAG, "thu STA '%s' (SSID %u byte, timeout %d ms)", ap->ssid,
             (unsigned)ssid_len, timeout_ms);
    if (esp_wifi_connect() != ESP_OK) {
        ESP_LOGW(TAG, "esp_wifi_connect loi cho '%s'", ap->ssid);
        return false;
    }

    const EventBits_t bits = xEventGroupWaitBits(s_ev, WIFI_GOT_IP_BIT | WIFI_FAILED_BIT, pdFALSE,
                                                 pdFALSE, pdMS_TO_TICKS(timeout_ms));
    if ((bits & WIFI_GOT_IP_BIT) != 0) {
        return true;
    }
    ESP_LOGW(TAG, "hong '%s' sau %d ms", ap->ssid, timeout_ms);
    /* Huy ket noi dang treo truoc khi chuyen slot. */
    (void)esp_wifi_disconnect();
    return false;
}

void wifi_mgr_start(const char *ap_ssid, const char *ap_pass, wifi_mgr_result_t *out) {
    if (out == NULL) {
        return;
    }
    (void)memset(out, 0, sizeof(*out));
    out->slot = -1;

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "esp_netif_init: %s", esp_err_to_name(err));
        return;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "esp_event_loop_create_default: %s", esp_err_to_name(err));
        return;
    }
    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&init_cfg);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "esp_wifi_init: %s", esp_err_to_name(err));
        return;
    }

    s_ev = xEventGroupCreate();
    if (s_ev == NULL) {
        ESP_LOGE(TAG, "khong tao duoc EventGroup");
        return;
    }
    esp_netif_create_default_wifi_sta();
    (void)esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_evh, NULL, NULL);
    (void)esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_evh, NULL,
                                              NULL);

    /* Danh sach mang den tu `wifi_secrets.local.h` (compile-time). */
    wifi_select_list_t list;
    const int count = wifi_select_build(&list, SPOT_WIFI_0_SSID, SPOT_WIFI_0_PASS,
                                        SPOT_WIFI_1_SSID, SPOT_WIFI_1_PASS);
    const int last_idx = nvs_read_last_idx();
    ESP_LOGI(TAG, "co %d mang uu tien, last_idx(NVS)=%d", count, last_idx);

    wifi_select_ctx_t ctx;
    wifi_select_init(&ctx, &list, last_idx);

    if (ctx.state != WIFI_SELECT_AP_FALLBACK &&
        esp_wifi_set_mode(WIFI_MODE_STA) == ESP_OK && esp_wifi_start() == ESP_OK) {
        /* Tat modem sleep: OTA + OCR stream khong bi tre 100-300 ms. */
        (void)esp_wifi_set_ps(WIFI_PS_NONE);

        /*
         * Vong thu tay: moi lan `esp_wifi_connect` + timeout la MOT lan thu.
         * Khong dung `xEventGroupWaitBits` voi timeout tong vi ta can biet
         * chinh xac slot nao that bai de ghi NVS dung slot vao duoc.
         */
        for (;;) {
            const int idx = wifi_select_current_idx(&ctx);
            if (idx < 0) {
                break;
            }
            if (try_slot(&ctx.list.ap[idx], WIFI_SELECT_STA_TIMEOUT_MS)) {
                wifi_select_on_success(&ctx);
                break;
            }
            wifi_select_on_failure(&ctx);
        }
    } else {
        ESP_LOGW(TAG, "khong co mang hop le hoac khong start duoc STA -> SoftAP");
        ctx.state = WIFI_SELECT_AP_FALLBACK;
    }

    ESP_LOGI(TAG, "ket qua chon mang: state=%s slot=%d", wifi_select_state_name(ctx.state),
             ctx.success_idx);

    if (ctx.state == WIFI_SELECT_STA_OK) {
        s_mode = WIFI_MGR_MODE_STA;
        s_slot = ctx.success_idx;
        /* Rang buoc "chi ghi khi doi": boot lai vao mang cu = khong ghi Flash. */
        if (wifi_select_need_persist(&ctx)) {
            nvs_write_last_idx(ctx.success_idx);
            out->nvs_written = true;
        }
        out->ok = true;
        out->sta = true;
        out->slot = ctx.success_idx;
        (void)snprintf(out->ip, sizeof(out->ip), "%s", s_ip);
        (void)snprintf(out->ssid, sizeof(out->ssid), "%s", s_ssid);
        ESP_LOGI(TAG, "STA OK: '%s' IP=%s (slot %d)", s_ssid, s_ip, ctx.success_idx);
        return;
    }

    /*
     * Ca 2 mang hong (hoac khong co mang nao cau hinh): bat SoftAP du phong va
     * GIU STA o APSTA de ESP-NOW tu phuc hoi khi router tro lai.
     */
    if (start_softap(ap_ssid, ap_pass, count > 0)) {
        s_slot = -1;
        out->ok = true;
        out->sta = false;
        out->slot = -1;
        (void)snprintf(out->ip, sizeof(out->ip), "%s", s_ip);
    } else {
        out->ok = false;
    }
}

wifi_mgr_mode_t wifi_mgr_mode(void) { return s_mode; }

uint8_t wifi_mgr_channel(void) {
    uint8_t channel = 0;
    wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
    if (esp_wifi_get_channel(&channel, &second) != ESP_OK) {
        return 0;
    }
    return channel;
}

int8_t wifi_mgr_rssi(void) {
    if (!s_sta_up) {
        return 0;
    }
    wifi_ap_record_t ap = {0};
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) {
        return 0;
    }
    return ap.rssi;
}

const char *wifi_mgr_ssid(void) {
    if (!s_sta_up) {
        return "";
    }
    return s_ssid;
}

const char *wifi_mgr_ip(void) {
    return s_ip[0] != '\0' ? s_ip : "0.0.0.0";
}

int wifi_mgr_slot(void) { return s_slot; }
