/**
 * @file main.c
 * @brief Diem vao ESP32-S3: NVS -> Wi-Fi -> link -> MQTT -> vong lap.
 *
 * Thu tu quan trong:
 *   1. NVS (Wi-Fi credentials, MQTT URI, topic prefix)
 *   2. Wi-Fi STA — ESP-NOW can Wi-Fi da chay de biet kenh
 *   3. 3 duong UART
 *   4. ESP-NOW (CAM) + MQTT, chi khi co Wi-Fi
 *   5. Vong lap chinh
 *
 * Neu thieu cau hinh trong NVS, bo qua Wi-Fi/MQTT va van chay phan dieu khien
 * cong — day la duong demo offline.
 */

#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"

#include "app_gateway.h"
#include "gateway_pins.h"
#include "port_link_cam.h"
#include "port_link_h7.h"
#include "port_link_p4.h"
#include "port_mqtt.h"

static const char *TAG = "main";

void app_main(void) {
    ESP_LOGI(TAG, "spot-telemetry gateway booting");

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        /* Flash moi hoac layout doi: xoa va tao lai, mat credentials. */
        ESP_LOGW(TAG, "NVS can duoc xoa (%s)", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    bool online = app_wifi_connect();
    if (online) {
        ESP_LOGI(TAG, "Wi-Fi xong, tiep tuc link + MQTT");
    } else {
        ESP_LOGW(TAG, "khong co mang nao dung duoc, chay offline");
    }

    /* Duong toi H7 la bat buoc: khong co no thi khong dieu khien duoc cong. */
    if (!port_link_h7_init()) {
        ESP_LOGE(TAG, "khong khoi tao duoc UART0 (H7)");
    }
    (void)port_link_p4_init();

    if (online) {
        /*
         * ESP-NOW can Wi-Fi da start; `app_wifi_connect` da goi
         * `esp_wifi_start()` nen init ESP-NOW o day hop le.
         */
        (void)port_link_cam_init();
        port_mqtt_start();
    } else {
        ESP_LOGW(TAG, "ESP-NOW va MQTT tam tat (khong co Wi-Fi)");
    }

    ESP_LOGI(TAG, "vao vong lap chinh");
    app_gateway_run();
}
