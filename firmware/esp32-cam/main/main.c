/**
 * @file main.c
 * @brief Diem vao ESP32-CAM: NVS -> Wi-Fi (ESP-NOW) -> camera -> link -> loop.
 *
 * ESP32-CAM khong can ket noi AP: ESP-NOW chi can radio bat, kenh phai trung
 * voi ESP32-S3. Kenh nap qua menuconfig (`CONFIG_CAM_ESPNOW_CHANNEL`), vi CAM
 * khong biet kenh cua AP truoc khi S3 gui frame dau tien.
 */

#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "app_cam.h"
#include "cam_link.h"
#include "cam_port_capture.h"
#include "cam_port_ocr.h"

static const char *TAG = "main";

void app_main(void) {
    ESP_LOGI(TAG, "spot-telemetry ESP32-CAM booting");

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS can duoc xoa (%s)", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    if (!cam_port_capture_init()) {
        ESP_LOGE(TAG, "camera khong khoi tao duoc — kiem tra cap nguon 5V");
        /* Van chay: khong co camera thi moi capture se tra ocr_error. */
    }

    if (!cam_port_ocr_available()) {
        ESP_LOGW(TAG, "chua co engine OCR: moi capture se tra ocr_error (fallback RFID)");
    }

    bool wifi = cam_link_wifi_start();
    if (wifi) {
        (void)cam_link_set_channel((uint8_t)CONFIG_CAM_ESPNOW_CHANNEL);
    } else {
        ESP_LOGW(TAG, "khong bat duoc Wi-Fi — chi con UART1");
    }

    if (!cam_link_init(wifi)) {
        ESP_LOGE(TAG, "khong co duong nao toi ESP32-S3 (ca UART1 lan ESP-NOW)");
    }

    app_cam_run();
}
