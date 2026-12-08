/**
 * @file main.c
 * @brief Diem vao ESP32-P4: NVS -> console -> UART2 -> vong lap chatbot.
 *
 * Khong co LLM tren board: xem `.work/research-p4-runtime.md`. Chatbot chay
 * bang luat (`chatbot_intent` + `chatbot_reply`), du lieu lay tu ESP32-S3 qua
 * UART2. P4 khong bao gio goi Supabase truc tiep.
 */

#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"

#include "app_p4.h"
#include "chatbot_console.h"
#include "chatbot_link.h"
#include "port_display.h"
#include "ui_p4.h"

static const char *TAG = "main";

void app_main(void) {
    ESP_LOGI(TAG, "spot-telemetry ESP32-P4 chatbot booting");

    esp_err_t err = nvs_flash_init();
    if (err == ESP_ERR_NVS_NO_FREE_PAGES || err == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_LOGW(TAG, "NVS can duoc xoa (%s)", esp_err_to_name(err));
        ESP_ERROR_CHECK(nvs_flash_erase());
        err = nvs_flash_init();
    }
    ESP_ERROR_CHECK(err);

    if (!chat_link_init()) {
        ESP_LOGE(TAG, "khong khoi tao duoc UART2 (ESP32-S3)");
    }
    if (!chat_console_init()) {
        ESP_LOGW(TAG, "khong mo duoc console nhap lieu");
    }

    /*
     * Man hinh la phu tro: hong man hinh thi chatbot van phai chay qua console.
     * Khong dung ESP_ERROR_CHECK o day la co chu dich.
     */
    if (p4_display_init()) {
        ui_p4_create();
        ui_p4_add_system_line(
            "Chao ban. Hoi: con may cho trong / o nao dang trong / xe cua toi o dau.");
    } else {
        ESP_LOGW(TAG, "khong khoi tao duoc man hinh MIPI-DSI, chi dung console");
    }

    app_p4_run();
}
