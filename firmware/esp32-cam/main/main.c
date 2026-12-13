/**
 * @file main.c
 * @brief Diem vao ESP32-CAM: NVS -> Arena OCR -> Wi-Fi -> Camera -> Web/OTA -> Link.
 *
 * THU TU KHOI TAO LA BAT BUOC, khong phai tuy chon:
 *
 *   1. `nvs_flash_init`  — Wi-Fi/PHY can NVS truoc khi luu hieu chuan.
 *   2. `cam_ocr_prealloc_arena` — cap 108 KB INTERNAL_DRAM khi bo nho con lien
 *      tuc. Neu doi sau khi Wi-Fi & camera da cap buffer, khung lon nhat bi
 *      phan manh va Arena tut xuong PSRAM (cham ~3x).
 *   3. `cam_wifi_start`  — radio + IP cho ESP-NOW va endpoint OTA. PHAI truoc
 *      camera: `phy_init` ghi Flash hieu chuan, chay cung luc camera DMA se
 *      xung dot cache.
 *   4. `cam_port_capture_init` — OV2640 (PWDN power-cycle 3 lan).
 *   5. `cam_link_init`   — UART1 + ESP-NOW tren kenh hien tai cua radio.
 *   6. `cam_web_start_servers` — `/`, `/capture`, `/flash`, `/config`,
 *      `/health`, `/logs`, `/ocr`, `POST /ota` (port 80) + `/stream` (81).
 *
 * Co hai che do mang, ca hai deu lay dung mot radio:
 *   - STA vao LAN  -> IP that (VD 192.168.1.9), ESP-NOW trung kenh voi S3,
 *     OTA qua `http://<ip>/ota`.
 *   - STA that bai -> APSTA voi SoftAP `ESP32-CAM-EDGE`, OTA qua
 *     `http://192.168.4.1/ota`. STA van chay de ESP-NOW tu phuc hoi.
 *
 * Che do bench (AP rieng, khong ESP-NOW) da duoc bo: no trung chuc nang voi
 * SoftAP du phong o tren nhung tranh radio voi ESP-NOW va khong co `/ocr`.
 */

#include "esp_log.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "nvs_flash.h"
#include "sdkconfig.h"

#include "app_cam.h"
#include "cam_link.h"
#include "cam_ocr_engine.h"
#include "cam_port_capture.h"
#include "cam_port_ocr.h"
#include "cam_web.h"
#include "cam_wifi.h"

static const char *TAG = "main";

void app_main(void) {
    ESP_LOGI(TAG, "spot-telemetry ESP32-CAM boot (SpotLPR-V3 INT8 + Wi-Fi OTA)");

    /* Log hook SOM NHAT co the: moi dong sau day doc duoc qua GET /logs. */
    cam_web_init_log_hook();

    /* Ban OTA hien tai hop le -> bootloader khong rollback sau khi reboot OTA. */
    esp_ota_mark_app_valid_cancel_rollback();

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS can xoa (%s)", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    /* (2) Arena truoc Wi-Fi/camera — xem ghi chu dau file. */
    cam_ocr_prealloc_arena();

    /* (3) Radio + mang. */
    char ip[20] = {0};
    const bool wifi_ok = cam_wifi_start(ip, sizeof(ip));

    /* (4) Camera. */
    if (!cam_port_capture_init()) {
        ESP_LOGE(TAG, "camera khong khoi tao duoc — kiem tra cap 5V / FFC OV2640");
        /* Van chay: moi `capture` se tra `ocr_error` -> S3 fallback RFID. */
    }

    /* (5) Link toi S3: ESP-NOW chi khi radio san sang. */
    if (!cam_link_init(wifi_ok)) {
        ESP_LOGE(TAG, "khong co duong nao toi ESP32-S3 (ca UART1 lan ESP-NOW)");
    }

    /* (6) HTTP: OTA + debug online. */
    if (wifi_ok) {
        if (cam_web_start_servers()) {
            ESP_LOGI(TAG, "Web/OTA: http://%s/   health: http://%s/health   OTA: POST http://%s/ota",
                     ip, ip, ip);
            ESP_LOGI(TAG, "Stream: http://%s:81/stream   OCR: http://%s/ocr", ip, ip);
        } else {
            ESP_LOGE(TAG, "khong mo duoc HTTP server — van con link NDJSON toi S3");
        }
    } else {
        ESP_LOGE(TAG, "khong co mang: OTA qua Wi-Fi khong dung duoc lan nay");
    }

    ESP_LOGI(TAG, "OCR engine: %s | Arena: %s", cam_port_ocr_available() ? "ready" : "unavailable",
             cam_ocr_ready() ? "ok" : "thieu");

    app_cam_run();
}
