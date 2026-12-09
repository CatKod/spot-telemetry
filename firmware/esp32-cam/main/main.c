/**
 * @file main.c
 * @brief Diem vao ESP32-CAM: NVS -> (bench hoac ESP-NOW) -> camera -> link.
 *
 * Binh thuong ESP32-CAM khong can ket noi AP: ESP-NOW chi can radio bat, kenh
 * phai trung voi ESP32-S3. Kenh nap qua menuconfig (`CONFIG_CAM_ESPNOW_CHANNEL`),
 * vi CAM khong biet kenh cua AP truoc khi S3 gui frame dau tien.
 *
 * Co MOT ngoai le quan trong: `CONFIG_CAM_BENCH_MODE` dung cung radio voi
 * ESP-NOW. Khi bench bat, node phat AP rieng va KHONG khoi tao ESP-NOW — mot
 * radio khong the vua lam AP vua cho ESP-NOW tren cung kenh, va che do bench
 * ton tai dung de board noi duoc khi *chua co* S3. Uu tien duoc ghi ro trong
 * `choose_radio()` thay vi de hai duong tranh nhau.
 */

#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "app_cam.h"
#include "cam_link.h"
#include "cam_port_bench.h"
#include "cam_port_capture.h"
#include "cam_port_ocr.h"

static const char *TAG = "main";

/**
 * Khoi tao duong vo tuyen va tra ve true neu co link toi S3.
 *
 * Bench thang ESP-NOW khi duoc bat: no la che do duoc chon tu menuconfig cho
 * mot board khong co gateway, nen im lang cho ESP-NOW that bai moi la sai.
 * UART1 van duoc bat trong ca hai truong hop, nen khi co day thi van noi duoc.
 */
static bool choose_radio(void) {
#if CONFIG_CAM_BENCH_MODE
    ESP_LOGW(TAG, "BENCH MODE: phat AP \"%s\" — khong khoi tao ESP-NOW", CONFIG_CAM_BENCH_SSID);
    if (!cam_port_bench_start()) {
        ESP_LOGE(TAG, "bench mode that bai — chi con UART1");
    }
    /* Bench van can UART1 de khong mat duong day khi vua cam cap. */
    return cam_link_init(false);
#else
    const bool wifi = cam_link_wifi_start();
    if (wifi) {
        (void)cam_link_set_channel((uint8_t)CONFIG_CAM_ESPNOW_CHANNEL);
    } else {
        ESP_LOGW(TAG, "khong bat duoc Wi-Fi — chi con UART1");
    }
    return cam_link_init(wifi);
#endif
}

void app_main(void) {
    ESP_LOGI(TAG, "spot-telemetry ESP32-CAM booting");

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS can duoc xoa (%s)", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    /*
     * Camera khoi tao TRUOC radio: bench can PSRAM/heap that de /health noi
     * dung, va driver camera cap PSRAM luc init nen so do sau do se sai.
     */
    if (!cam_port_capture_init()) {
        ESP_LOGE(TAG, "camera khong khoi tao duoc — kiem tra cap nguon 5V");
        /* Van chay: khong co camera thi moi capture se tra ocr_error. */
    }

    if (!cam_port_ocr_available()) {
        ESP_LOGW(TAG, "chua co engine OCR: moi capture se tra ocr_error (fallback RFID)");
    }

    if (!choose_radio()) {
        ESP_LOGE(TAG, "khong co duong nao toi ESP32-S3 (ca UART1 lan ESP-NOW)");
    }

    app_cam_run();
}
