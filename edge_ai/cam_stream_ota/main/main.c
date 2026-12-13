#include <stdio.h>

#include "esp_log.h"
#include "esp_ota_ops.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "cam_web.h"
#include "ocr_engine.h"
#include "wifi_mgr.h"

static const char *TAG = "main";

void app_main(void) {
    /* Bat ring-buffer log som nhat co the de xem duoc qua /logs. */
    cam_web_init_log_hook();

    /* Danh dau ban OTA hien tai hop le de bootloader khong rollback. */
    esp_ota_mark_app_valid_cancel_rollback();

    /* Cap phat truoc 96 KB Tensor Arena trong DRAM noi TRUOC khi Wi-Fi & Camera phan manh DRAM. */
    ocr_engine_prealloc_arena();

    /* Khoi tao Wi-Fi truoc camera de phy_init ghi Flash hieu chuan khong xung dot Camera DMA. */
    char ip[20] = {0};
    bool wifi_ok = wifi_mgr_start(ip, sizeof(ip));

    if (!cam_web_init_camera()) {
        ESP_LOGE(TAG, "Camera loi, kiem tra nguon 5V / cap OV2640");
    }

    if (wifi_ok) {
        if (cam_web_start_servers()) {
            ESP_LOGI(TAG, "Mo trinh duyet tai: http://%s/  (Stream: http://%s:81/stream)", ip, ip);
        }
    }

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(10000));
    }
}
