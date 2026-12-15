/**
 * @file cam_wifi.c
 * @brief ESP32-CAM (kenh ESP-NOW + IP OTA) dung chung `wifi_mgr` cua
 *        `firmware/shared`: thu 2 mang uu tien, ghi NVS `last_idx`, roi ve
 *        SoftAP `SpotTelemetry-CAM`.
 *
 * VI SAO chi la wrapper:
 *   Logic thu mang / ghi NVS / SoftAP da nam trong `firmware/shared/wifi_mgr.c`
 *   (lop ESP-IDF) + `wifi_select.c` (thuan C, 66 assertion host). File nay chi
 *   con ten va mac dinh rieng cua CAM (SSID SoftAP, tieng Viet trong log) —
 *   neu viet lai vong lap thu mang o day thi hai firmware lai troi lech nhau
 *   y nhu truoc.
 *
 * MOT nguoi quan ly radio: `wifi_mgr` la noi duy nhat goi `esp_wifi_init()` /
 * `esp_wifi_set_mode()`. `cam_link.c` chi DOC kenh hien tai roi moi
 * `esp_now_init()`.
 */

#include "cam_wifi.h"

#include <string.h>

#include "esp_log.h"
#include "mdns.h"
#include "sdkconfig.h"

#include "wifi_mgr.h"

static const char *TAG = "cam_wifi";

/* SSID SoftAP du phong. Giu ten cu de ai da luu profile khong bi lech. */
#ifndef CONFIG_CAM_AP_SSID
#define CONFIG_CAM_AP_SSID "SpotTelemetry-CAM"
#endif
#ifndef CONFIG_CAM_AP_PASS
#define CONFIG_CAM_AP_PASS "spotcam123"
#endif

static cam_wifi_mode_t s_mode = CAM_WIFI_MODE_NONE;

/**
 * Khoi tao mDNS (`spot-cam.local`) cho ca STA lan SoftAP.
 * PHAI goi ngay sau khi mang len va TRUOC `cam_port_capture_init()`.
 */
static void start_mdns(void) {
    esp_err_t err = mdns_init();
    if (err != ESP_OK && err != ESP_ERR_INVALID_STATE) {
        ESP_LOGW(TAG, "mdns_init loi: %s", esp_err_to_name(err));
        return;
    }
    err = mdns_hostname_set("spot-cam");
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "mdns_hostname_set loi: %s", esp_err_to_name(err));
        return;
    }
    (void)mdns_instance_name_set("Spot Telemetry ESP32-CAM");
    err = mdns_service_add("SpotCam Web/OTA", "_http", "_tcp", 80, NULL, 0);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "mdns_service_add(_http) loi: %s", esp_err_to_name(err));
        return;
    }
    ESP_LOGI(TAG, "mDNS san sang: http://spot-cam.local/");
}

bool cam_wifi_start(char *out_ip, size_t out_len) {
    if (out_ip != NULL && out_len > 0) {
        out_ip[0] = '\0';
    }

    wifi_mgr_result_t res;
    /*
     * `wifi_mgr` tu thu 2 mang theo thu tu NVS quyet dinh, va CHI ghi NVS khi
     * mang vua vao khac mang da nho (xem `wifi_select_should_persist`).
     *
     * Luu y ve rang buoc vat ly cua CAM: ham nay ghi NVS (`nvs_write_last_idx`)
     * nen NO PHAI CHAY TRUOC `cam_port_capture_init()`. Ghi Flash trong luc DMA
     * camera dang chay gay interrupt-watchdog — da do that, xem main.c.
     */
    wifi_mgr_start(CONFIG_CAM_AP_SSID, CONFIG_CAM_AP_PASS, &res);

    if (!res.ok) {
        ESP_LOGE(TAG, "khong co mang nao dung duoc (ca STA lan SoftAP)");
        s_mode = CAM_WIFI_MODE_NONE;
        return false;
    }

    s_mode = res.sta ? CAM_WIFI_MODE_STA : CAM_WIFI_MODE_APSTA;
    if (out_ip != NULL && out_len > 0) {
        (void)strncpy(out_ip, res.ip, out_len - 1);
        out_ip[out_len - 1] = '\0';
    }

    if (res.sta) {
        ESP_LOGI(TAG, "STA '%s' (slot %d) IP=%s%s", res.ssid, res.slot, res.ip,
                 res.nvs_written ? " [da cap nhat NVS last_idx]" : "");
    } else {
        ESP_LOGW(TAG, "chi co SoftAP '%s' IP=%s — OTA qua http://192.168.4.1/ota",
                 CONFIG_CAM_AP_SSID, res.ip);
    }

    /* Khoi tao mDNS TRUOC khi camera DMA bat dau (main.c buoc 4). */
    start_mdns();
    return true;
}

cam_wifi_mode_t cam_wifi_mode(void) { return s_mode; }

uint8_t cam_wifi_channel(void) { return wifi_mgr_channel(); }

int8_t cam_wifi_rssi(void) { return wifi_mgr_rssi(); }

const char *cam_wifi_ip(void) { return wifi_mgr_ip(); }
