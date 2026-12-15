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
#include "cam_boot_stage.h"
#include "cam_link.h"
#include "cam_ocr_engine.h"
#include "cam_port_capture.h"
#include "cam_port_ocr.h"
#include "cam_web.h"
#include "cam_wifi.h"

static const char *TAG = "main";

/**
 * True khi image dang chay la ban vua OTA va bootloader dang cho xac nhan.
 * Chi luc do moi can goi `esp_ota_mark_app_valid_cancel_rollback()`; ban nap
 * bang tay (esptool) la ESP_OTA_IMG_VALID va khong can dong nay.
 */
static bool ota_pending_verify(void) {
    const esp_partition_t *running = esp_ota_get_running_partition();
    if (running == NULL) {
        return false;
    }
    esp_ota_img_states_t state;
    if (esp_ota_get_state_partition(running, &state) != ESP_OK) {
        return false;
    }
    return state == ESP_OTA_IMG_PENDING_VERIFY;
}


void app_main(void) {
    ESP_LOGI(TAG, "spot-telemetry ESP32-CAM boot (SpotLPR-V3 INT8 + Wi-Fi OTA)");

    /* Log hook SOM NHAT co the: moi dong sau day doc duoc qua GET /logs. */
    cam_web_init_log_hook();

    /*
     * Boot vua OTA xong: image dang o trang thai PENDING_VERIFY. KHONG duoc
     * mark valid ngay o day — phai doi den khi Wi-Fi + HTTP server that su len
     * (xem cuoi app_main). Board nay khong co duong USB de cuu, nen mot ban
     * firmware "boot duoc nhung mat mang" ma da mark valid la mat luon OTA.
     * Neu het thoi gian cho ma van khong co mang -> reboot, bootloader tu
     * rollback ve slot cu (da VALID) va board tro lai ban dang chay duoc.
     */
    const bool ota_pending = ota_pending_verify();
    if (ota_pending) {
        ESP_LOGW(TAG, "boot tu OTA moi: cho Wi-Fi/HTTP de xac nhan truoc khi mark valid");
    }

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS can xoa (%s)", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    /* Checkpoint: NVS san sang (2). */
    cam_boot_stage_snapshot_prev();
    const uint32_t prev_stage = cam_boot_stage_read();
    cam_boot_stage(2);
    ESP_LOGW(TAG, "Boot stage: lan truoc dung o %lu, lan nay bat dau tu 2",
             (unsigned long)prev_stage);

    /* (2) Arena truoc Wi-Fi/camera — xem ghi chu dau file. */
#if CONFIG_CAM_BOOT_PROBE >= 1
    ESP_LOGW(TAG, "PROBE>=1: bo qua prealloc arena OCR");
#else
    cam_ocr_prealloc_arena();
#endif
    cam_boot_stage(3);

    /* (3) Radio + mang. */
    char ip[20] = {0};
    const bool wifi_ok = cam_wifi_start(ip, sizeof(ip));
    cam_boot_stage(4);

    /*
     * XAC NHAN BAN OTA NGAY TAI DAY, TRUOC KHI CAMERA KHOI TAO.
     *
     * Do la rang buoc vat ly, khong phai so thich: `esp_ota_mark_app_valid`
     * ghi Flash (partition otadata) va tren board nay ghi Flash trong luc DMA
     * camera dang chay gay interrupt-watchdog (do that: probe giu camera chet
     * `int_wdt` sau ~1-2 s, probe bo camera song on dinh). Chinh vi vay handler
     * `/ota` cung `cam_port_capture_deinit()` truoc `esp_ota_begin()` (xem
     * cam_web.c).
     *
     * Dieu kien "song" la `wifi_ok`: co IP trong LAN nghia la con duong OTA lan
     * sau. HTTP server chi la mot lan goi `httpd_start` sau do vai tram ms, va
     * OTA khong phu thuoc camera — camera hong thi `/ocr` tra `ocr_error` va S3
     * fallback RFID, khong phai ly do de rollback ca ban firmware.
     */
    if (ota_pending) {
        if (wifi_ok) {
            esp_ota_mark_app_valid_cancel_rollback();
            cam_boot_stage(8);
            ESP_LOGI(TAG, "OTA moi xac nhan hop le (Wi-Fi %s OK): huy rollback", ip);
        } else {
            ESP_LOGE(TAG, "OTA moi KHONG co Wi-Fi -> reboot de bootloader rollback");
            vTaskDelay(pdMS_TO_TICKS(1500)); /* kip in log ra UART0 */
            esp_restart();
        }
    }

    /* (4) Camera. */
#if CONFIG_CAM_BOOT_PROBE >= 2
    ESP_LOGW(TAG, "PROBE>=2: bo qua khoi tao camera");
#else
    if (!cam_port_capture_init()) {
        ESP_LOGE(TAG, "camera khong khoi tao duoc — kiem tra cap 5V / FFC OV2640");
        /* Van chay: moi `capture` se tra `ocr_error` -> S3 fallback RFID. */
    }
#endif
    cam_boot_stage(5);

    /* (5) Link toi S3: ESP-NOW chi khi radio san sang. */
#if CONFIG_CAM_BOOT_PROBE >= 3
    ESP_LOGW(TAG, "PROBE>=3: bo qua link UART1/ESP-NOW toi S3");
#else
    if (!cam_link_init(wifi_ok)) {
        ESP_LOGE(TAG, "khong co duong nao toi ESP32-S3 (ca UART1 lan ESP-NOW)");
    }
#endif
    cam_boot_stage(6);

    /* (6) HTTP: OTA + debug online. */
    if (wifi_ok) {
        if (cam_web_start_servers()) {
            ESP_LOGI(TAG, "Web/OTA: http://spot-cam.local/ (IP: http://%s/)", ip);
            ESP_LOGI(TAG, "Health: http://spot-cam.local/health   OTA: POST http://spot-cam.local/ota");
            ESP_LOGI(TAG, "Stream: http://%s:81/stream   OCR: http://spot-cam.local/ocr", ip);
        } else {
            ESP_LOGE(TAG, "khong mo duoc HTTP server — van con link NDJSON toi S3");
        }
    } else {
        ESP_LOGE(TAG, "khong co mang: OTA qua Wi-Fi khong dung duoc lan nay");
    }
    cam_boot_stage(7);

    ESP_LOGI(TAG, "OCR engine: %s | Arena: %s", cam_port_ocr_available() ? "ready" : "unavailable",
             cam_ocr_ready() ? "ok" : "thieu");

    app_cam_run();
}
