#include "wifi_mgr.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_mac.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/event_groups.h"
#include "nvs_flash.h"

static const char *TAG = "wifi_mgr";

#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1
#define STA_MAX_RETRY      5

static EventGroupHandle_t s_wifi_ev;
static int s_retry_num;
static char s_ip_str[20];
static bool s_ap_fallback_active;

static void wifi_event_handler(void *arg, esp_event_base_t event_base,
                               int32_t event_id, void *event_data) {
    (void)arg;
    if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (event_base == WIFI_EVENT && event_id == WIFI_EVENT_STA_DISCONNECTED) {
        if (s_ap_fallback_active) {
            /* Van giu ket noi thu lai STA trong che do APSTA ma khong xoa Tang2. */
            esp_wifi_connect();
        } else if (s_retry_num < STA_MAX_RETRY) {
            s_retry_num++;
            ESP_LOGW(TAG, "STA mat ket noi, thu lai (%d/%d)...", s_retry_num, STA_MAX_RETRY);
            esp_wifi_connect();
        } else {
            xEventGroupSetBits(s_wifi_ev, WIFI_FAIL_BIT);
        }
    } else if (event_base == IP_EVENT && event_id == IP_EVENT_STA_GOT_IP) {
        ip_event_got_ip_t *event = (ip_event_got_ip_t *)event_data;
        snprintf(s_ip_str, sizeof(s_ip_str), IPSTR, IP2STR(&event->ip_info.ip));
        s_retry_num = 0;
        ESP_LOGI(TAG, "STA da ket noi '%s': IP=%s", CONFIG_EDGE_CAM_WIFI_SSID, s_ip_str);
        xEventGroupSetBits(s_wifi_ev, WIFI_CONNECTED_BIT);
    }
}

static void configure_ap(wifi_config_t *ap_cfg) {
    memset(ap_cfg, 0, sizeof(*ap_cfg));
    snprintf((char *)ap_cfg->ap.ssid, sizeof(ap_cfg->ap.ssid), "%s", CONFIG_EDGE_CAM_AP_SSID);
    ap_cfg->ap.ssid_len = (uint8_t)strlen((const char *)ap_cfg->ap.ssid);
    snprintf((char *)ap_cfg->ap.password, sizeof(ap_cfg->ap.password), "%s", CONFIG_EDGE_CAM_AP_PASS);
    ap_cfg->ap.channel = 1;
    ap_cfg->ap.max_connection = 4;
    ap_cfg->ap.authmode =
        strlen(CONFIG_EDGE_CAM_AP_PASS) >= 8 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;
}

static bool start_softap_only(char *out_ip, size_t out_len) {
    ESP_ERROR_CHECK(esp_wifi_stop());
    esp_netif_create_default_wifi_ap();

    wifi_config_t ap_cfg;
    configure_ap(&ap_cfg);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_AP));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());

    snprintf(out_ip, out_len, "192.168.4.1");
    ESP_LOGI(TAG, "SoftAP san sang: SSID='%s' pass='%s' IP=%s",
             CONFIG_EDGE_CAM_AP_SSID, CONFIG_EDGE_CAM_AP_PASS, out_ip);
    return true;
}

/**
 * Khi STA khong ket noi duoc: bat them AP (che do WIFI_MODE_APSTA),
 * giu nguyen cau hinh STA ('Tang2') de tiep tuc thu ket noi lai neu mang co lai.
 */
static bool enable_ap_keep_sta(char *out_ip, size_t out_len) {
    s_ap_fallback_active = true;
    esp_netif_create_default_wifi_ap();

    wifi_config_t ap_cfg;
    configure_ap(&ap_cfg);

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_APSTA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_AP, &ap_cfg));

    snprintf(out_ip, out_len, "192.168.4.1");
    ESP_LOGW(TAG, "Bat them SoftAP '%s' (pass='%s', IP=%s) — van giu STA '%s'",
             CONFIG_EDGE_CAM_AP_SSID, CONFIG_EDGE_CAM_AP_PASS, out_ip, CONFIG_EDGE_CAM_WIFI_SSID);
    return true;
}

bool wifi_mgr_start(char *out_ip, size_t out_len) {
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());

    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&cfg));

    if (strlen(CONFIG_EDGE_CAM_WIFI_SSID) == 0) {
        ESP_LOGI(TAG, "Khong cau hinh STA SSID -> bat SoftAP mac dinh");
        return start_softap_only(out_ip, out_len);
    }

    s_wifi_ev = xEventGroupCreate();
    esp_netif_create_default_wifi_sta();

    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        WIFI_EVENT, ESP_EVENT_ANY_ID, &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(
        IP_EVENT, IP_EVENT_STA_GOT_IP, &wifi_event_handler, NULL, NULL));

    wifi_config_t sta_cfg = {0};
    snprintf((char *)sta_cfg.sta.ssid, sizeof(sta_cfg.sta.ssid), "%s", CONFIG_EDGE_CAM_WIFI_SSID);
    snprintf((char *)sta_cfg.sta.password, sizeof(sta_cfg.sta.password), "%s", CONFIG_EDGE_CAM_WIFI_PASS);
    sta_cfg.sta.threshold.authmode =
        strlen(CONFIG_EDGE_CAM_WIFI_PASS) > 0 ? WIFI_AUTH_WPA2_PSK : WIFI_AUTH_OPEN;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &sta_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    /* Tat Wi-Fi modem sleep de tranh tre 100-300ms khi stream & OTA. */
    ESP_ERROR_CHECK(esp_wifi_set_ps(WIFI_PS_NONE));

    EventBits_t bits = xEventGroupWaitBits(
        s_wifi_ev, WIFI_CONNECTED_BIT | WIFI_FAIL_BIT, pdFALSE, pdFALSE, pdMS_TO_TICKS(12000));

    if (bits & WIFI_CONNECTED_BIT) {
        snprintf(out_ip, out_len, "%s", s_ip_str);
        return true;
    }

    ESP_LOGW(TAG, "Khong ket noi duoc '%s' -> mo them SoftAP (APSTA)", CONFIG_EDGE_CAM_WIFI_SSID);
    return enable_ap_keep_sta(out_ip, out_len);
}
