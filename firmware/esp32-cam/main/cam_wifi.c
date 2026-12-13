/**
 * @file cam_wifi.c
 * @brief Wi-Fi STA (kenh ESP-NOW + IP OTA) kem SoftAP du phong.
 *
 * Nguon goc: `edge_ai/cam_stream_ota/main/wifi_mgr.c` (da chay that), doi ten
 * Kconfig sang `CONFIG_CAM_WIFI_*` va them getter kenh/RSSI cho ESP-NOW.
 *
 * MOT nguoi quan ly radio: file nay khoi tao `esp_netif` + `esp_wifi` va la
 * nguoi duy nhat goi `esp_wifi_set_mode()`. `cam_link.c` chi doc kenh hien tai
 * roi moi `esp_now_init()` — hai ben cung goi `esp_wifi_init()` la duong tat
 * de gap ESP_ERR_INVALID_STATE luc boot.
 */

#include "cam_wifi.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

static const char *TAG = "cam_wifi";

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT BIT1
#define STA_MAX_RETRY 5

static EventGroupHandle_t s_wifi_ev;
static int s_retry_num;
static char s_ip_str[20];
static bool s_ap_fallback_active;
static cam_wifi_mode_t s_mode = CAM_WIFI_MODE_NONE;

static void wifi_event_handler(void *arg, esp_event_base_t event_base, int32_t event_id,
                               void *event_data) {
    (void)arg;
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_ap_fallback_active) {
            /* Van giu STA chay trong APSTA: tu ket noi lai khi AP tro lai. */
            esp_wifi_connect();
        } else if (s_retry_num < STA_MAX_RETRY) {
            s_retry_num++;
            ESP_LOGW(TAG, "STA mat ket noi, thu lai (%d/%d)...", s_retry_num, STA_MAX_RETRY);
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_wifi_ev, WIFI_FAIL_BIT);
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        const ip_event_got_ip_t *event = (const ip_event_got_ip_t *)event_data;
        (void)snprintf(s_ip_str, sizeof(s_ip_str), IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        ESP_LOGI(TAG, "STA vao LAN '%s': IP=%s", CONFIG_CAM_WIFI_SSID, s_ip_str);
        xEventGroupSetBits(s_wifi_ev, WIFI_CONNECTED_BIT);
    }
}

static void configure_ap(wifi_config_t *ap_cfg) {
    memset(ap_cfg, 0, sizeof(*ap_cfg));
    (void)snprintf((char *)ap_cfg->ap.ssid, sizeof(ap_cfg->ap.ssid), "%s", CONFIG_CAM_AP_SSID);
    ap_cfg->ap.ssid_len = (uint8_t)strlen((const char *)ap_cfg->ap.ssid);
    (void)snprintf((char *)ap_cfg->ap.password, sizeof(ap_cfg->ap.password), "%s",
                   CONFIG_CAM_AP_PASS);
    ap_cfg->ap.channel = 1;
    ap_cfg->ap.max_connection = 4;
    ap_cfg->ap.authmode =
        strlen(CONFIG_CAM_AP_PASS) >= 8 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
}

static bool start_softap_only(char *out_ip, size_t out_len) {
    esp_netif_create_default_wifi_ap();

    wifi_config_t ap_cfg;
    configure_ap(&ap_cfg);

    if (esp_wifi_set_mode(WIFI_MODE_AP) != ESP_OK ||
        esp_wifi_set_config(WIFI_IF_AP, &ap_cfg) != ESP_OK || esp_wifi_start() != ESP_OK) {
        ESP_LOGE(TAG, "khong bat duoc SoftAP");
        return false;
    }

    (void)snprintf(out_ip, out_len, "192.168.4.1");
    s_mode = CAM_WIFI_MODE_APSTA;
    ESP_LOGW(TAG, "SoftAP '%s' (pass='%s') IP=%s", CONFIG_CAM_AP_SSID, CONFIG_CAM_AP_PASS, out_ip);
    return true;
}

/**
 * STA khong vao duoc AP: bat them SoftAP o che do APSTA, GIU nguyen cau hinh
 * STA de ESP-NOW tu phuc hoi khi router tro lai.
 */
static bool enable_ap_keep_sta(char *out_ip, size_t out_len) {
    s_ap_fallback_active = true;
    esp_netif_create_default_wifi_ap();

    wifi_config_t ap_cfg;
    configure_ap(&ap_cfg);

    if (esp_wifi_set_mode(WIFI_MODE_APSTA) != ESP_OK ||
        esp_wifi_set_config(WIFI_IF_AP, &ap_cfg) != ESP_OK) {
        ESP_LOGE(TAG, "khong bat duoc APSTA");
        return false;
    }

    (void)snprintf(out_ip, out_len, "192.168.4.1");
    s_mode = CAM_WIFI_MODE_APSTA;
    ESP_LOGW(TAG, "Bat SoftAP '%s' IP=%s — van giu STA '%s' de ESP-NOW tu phuc hoi",
             CONFIG_CAM_AP_SSID, out_ip, CONFIG_CAM_WIFI_SSID);
    return true;
}

bool cam_wifi_start(char *out_ip, size_t out_len) {
    if (out_ip != NULL && out_len > 0) {
        out_ip[0] = '\0';
    }

    esp_err_t err = esp_netif_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "esp_netif_init: %s", esp_err_to_name(err));
        return false;
    }
    err = esp_event_loop_create_default();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "esp_event_loop_create_default: %s", esp_err_to_name(err));
        return false;
    }

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    err = esp_wifi_init(&cfg);
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGE(TAG, "esp_wifi_init: %s", esp_err_to_name(err));
        return false;
    }

    if (strlen(CONFIG_CAM_WIFI_SSID) == 0) {
        ESP_LOGI(TAG, "Khong cau hinh STA SSID -> chi bat SoftAP");
        return start_softap_only(out_ip, out_len);
    }

    s_wifi_ev = xEventGroupCreate();
    if (s_wifi_ev == NULL) {
        return false;
    }
    esp_netif_create_default_wifi_sta();

    (void)esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler,
                                              NULL, NULL);
    (void)esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler,
                                              NULL, NULL);

    wifi_config_t sta_cfg = {0};
    (void)snprintf((char *)sta_cfg.sta.ssid, sizeof(sta_cfg.sta.ssid), "%s",
                   CONFIG_CAM_WIFI_SSID);
    (void)snprintf((char *)sta_cfg.sta.password, sizeof(sta_cfg.sta.password), "%s",
                   CONFIG_CAM_WIFI_PASS);
    sta_cfg.sta.threshold.authmode =
        strlen(CONFIG_CAM_WIFI_PASS) > 0 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

    if (esp_wifi_set_mode(WIFI_MODE_STA) != ESP_OK ||
        esp_wifi_set_config(WIFI_IF_STA, &sta_cfg) != ESP_OK || esp_wifi_start() != ESP_OK) {
        ESP_LOGE(TAG, "khong start duoc STA");
        return false;
    }
    /* Tat modem sleep: stream + OTA khong bi tre 100-300 ms. */
    (void)esp_wifi_set_ps(WIFI_PS_NONE);

    const EventBits_t bits =
        xEventGroupWaitBits(s_wifi_ev, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT, pdFALSE, pdFALSE,
                            pdMS_TO_TICKS(CONFIG_CAM_WIFI_TIMEOUT_S * 1000));
    if ((bits & WIFI_CONNECTED_BIT) != 0) {
        s_mode = CAM_WIFI_MODE_STA;
        if (out_ip != NULL && out_len > 0) {
            (void)snprintf(out_ip, out_len, "%s", s_ip_str);
        }
        return true;
    }

    ESP_LOGW(TAG, "Khong vao duoc '%s' sau %d s -> mo them SoftAP (APSTA)", CONFIG_CAM_WIFI_SSID,
             CONFIG_CAM_WIFI_TIMEOUT_S);
    return enable_ap_keep_sta(out_ip, out_len);
}

cam_wifi_mode_t cam_wifi_mode(void) { return s_mode; }

uint8_t cam_wifi_channel(void) {
    uint8_t channel = 0;
    wifi_second_chan_t second = WIFI_SECOND_CHAN_NONE;
    if (esp_wifi_get_channel(&channel, &second) != ESP_OK) {
        return 0;
    }
    return channel;
}

int8_t cam_wifi_rssi(void) {
    wifi_ap_record_t ap = {0};
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) {
        return 0;
    }
    return ap.rssi;
}
