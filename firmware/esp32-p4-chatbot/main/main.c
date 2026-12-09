/**
 * @file main.c
 * @brief Điểm vào ESP32-P4: NVS -> SD -> console -> UART2 -> vòng lặp chatbot.
 *
 * Về LLM: board CHƯA có model chạy on-device. Đường đi đã nghiên cứu và ghi
 * trong `.work/research-p4-llm-deep.md` — trần tham số thực tế với 32 MB PSRAM
 * là ~28–35M dense ở Q4, và KHÔNG có model tiếng Việt dựng sẵn nào < 30 MB
 * (Qwen2.5-0.5B Q2_K vẫn 339 MB). Muốn có chatbot LLM thật phải port `llama2.c`
 * + tự train model 15M–25M với tokenizer tiếng Việt 4–6K token.
 *
 * Vì vậy phiên này: chatbot vẫn chạy bằng luật (`chatbot_intent` + `chatbot_reply`),
 * nhưng đã dựng sẵn hạ tầng mà LLM cần — thẻ SD để chứa trọng số.
 */

#include "esp_log.h"
#include "esp_system.h"
#include "nvs_flash.h"

#include "app_p4.h"
#include "chatbot_console.h"
#include "chatbot_link.h"
#include "port_display.h"
#include "port_sd.h"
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

    /*
     * Thẻ SD là nơi chứa trọng số model. Không có thẻ thì chatbot vẫn chạy
     * (rule-based), nên đây là mất mát chức năng phụ, không phải lỗi khởi động.
     * format_if_mount_failed = false: KHÔNG xoá dữ liệu người dùng khi mount hỏng.
     */
    if (p4_sd_mount(false)) {
        p4_sd_print_info();
    } else {
        ESP_LOGW(TAG, "khong co the SD; model LLM (sau nay) se khong nap duoc");
    }

    if (!chat_link_init()) {
        ESP_LOGE(TAG, "khong khoi tao duoc UART2 (ESP32-S3)");
    }
    if (!chat_console_init()) {
        ESP_LOGW(TAG, "khong mo duoc console nhap lieu");
    }

    /*
     * Màn hình là phụ trợ: hỏng màn hình thì chatbot vẫn phải chạy qua console.
     * Không dùng ESP_ERROR_CHECK ở đây là có chủ đích.
     */
    if (p4_display_init()) {
        ui_p4_create();
        ui_p4_add_system_line(
            "Chao ban. Hoi: con may cho trong / o nao dang trong / xe cua toi o dau.");
        /*
         * Chỉ khởi động task LVGL SAU khi widget đã dựng xong. Cho task chạy
         * song song với `ui_p4_create` là mời tranh chấp khoá LVGL — xem ghi
         * chú trong `port_display.h`.
         */
        p4_display_start();
    } else {
        ESP_LOGW(TAG, "khong khoi tao duoc man hinh MIPI-DSI, chi dung console");
    }

    app_p4_run();
}
