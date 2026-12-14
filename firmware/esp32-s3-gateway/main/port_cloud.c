/**
 * @file port_cloud.c
 * @brief HTTPS client bat dong bo day telemetry ESP32-S3 -> Supabase Edge Function
 *        `ingest-telemetry` (khong can may tinh chay services/mqtt-bridge).
 */
#include "port_cloud.h"

#include <stdio.h>
#include <string.h>

#include "esp_crt_bundle.h"
#include "esp_http_client.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "spot_secrets.h"
#include "wifi_mgr.h"

#define TAG "port_cloud"

/* Cau hinh tu `firmware/shared/spot_secrets.local.h` (bi .gitignore loai).
 * KHONG hardcode URL hay API key trong file nguon nay. */
#ifndef SPOT_CLOUD_ENABLED
#define SPOT_CLOUD_ENABLED 0
#endif
#ifndef SPOT_CLOUD_INGEST_URL
#define SPOT_CLOUD_INGEST_URL ""
#endif
#ifndef SPOT_CLOUD_API_KEY
#define SPOT_CLOUD_API_KEY ""
#endif

#define CLOUD_QUEUE_LEN  8
#define CLOUD_BODY_MAX   640

typedef struct {
    char body[CLOUD_BODY_MAX];
} cloud_msg_t;

static QueueHandle_t s_queue = NULL;
static bool s_started = false;
/* Buffer tinh de port_cloud_enqueue khong cap phat 1.3 KB tren stack cua main task */
static cloud_msg_t s_enqueue_buf;
static cloud_msg_t s_drop_buf;

static void post_one(const char *body)
{
    esp_http_client_config_t cfg = {
        .url = SPOT_CLOUD_INGEST_URL,
        .method = HTTP_METHOD_POST,
        .timeout_ms = 6000,
        .crt_bundle_attach = esp_crt_bundle_attach,
    };
    esp_http_client_handle_t client = esp_http_client_init(&cfg);
    if (client == NULL) {
        ESP_LOGW(TAG, "khong khoi tao duoc HTTP client");
        return;
    }

    esp_http_client_set_header(client, "Content-Type", "application/json");
    esp_http_client_set_header(client, "apikey", SPOT_CLOUD_API_KEY);
    esp_http_client_set_post_field(client, body, (int)strlen(body));

    esp_err_t err = esp_http_client_perform(client);
    if (err == ESP_OK) {
        int status = esp_http_client_get_status_code(client);
        if (status >= 200 && status < 300) {
            ESP_LOGI(TAG, "ingest OK (HTTP %d)", status);
        } else {
            ESP_LOGW(TAG, "ingest HTTP %d", status);
        }
    } else {
        ESP_LOGW(TAG, "ingest loi ket noi: %s", esp_err_to_name(err));
    }

    esp_http_client_cleanup(client);
}

static void cloud_tx_task(void *arg)
{
    (void)arg;
    cloud_msg_t msg;
    for (;;) {
        if (xQueueReceive(s_queue, &msg, portMAX_DELAY) != pdTRUE) {
            continue;
        }
        if (wifi_mgr_mode() != WIFI_MGR_MODE_STA) {
            continue;
        }
        post_one(msg.body);
    }
}

void port_cloud_start(void)
{
    if (s_started) {
        return;
    }
#if !SPOT_CLOUD_ENABLED
    ESP_LOGW(TAG, "SPOT_CLOUD_ENABLED=0 -> bo qua HTTPS ingest (cau hinh trong spot_secrets.local.h)");
    return;
#endif
    if (SPOT_CLOUD_INGEST_URL[0] == '\0' || SPOT_CLOUD_API_KEY[0] == '\0') {
        ESP_LOGW(TAG, "thieu SPOT_CLOUD_INGEST_URL / SPOT_CLOUD_API_KEY -> bo qua HTTPS ingest");
        return;
    }
    s_queue = xQueueCreate(CLOUD_QUEUE_LEN, sizeof(cloud_msg_t));
    if (s_queue == NULL) {
        ESP_LOGE(TAG, "khong tao duoc queue cloud_tx");
        return;
    }
    if (xTaskCreate(cloud_tx_task, "cloud_tx", 6144, NULL, 3, NULL) != pdPASS) {
        ESP_LOGE(TAG, "khong tao duoc task cloud_tx");
        return;
    }
    s_started = true;
    ESP_LOGI(TAG, "HTTPS ingest san sang -> %s", SPOT_CLOUD_INGEST_URL);
}

bool port_cloud_enqueue(const char *type, const char *payload_json)
{
    if (!s_started || s_queue == NULL || type == NULL || payload_json == NULL) {
        return false;
    }
    int n = snprintf(s_enqueue_buf.body, sizeof(s_enqueue_buf.body),
                     "{\"type\":\"%s\",\"payload\":%s}", type, payload_json);
    if (n <= 0 || (size_t)n >= sizeof(s_enqueue_buf.body)) {
        return false;
    }
    /* Neu queue day, bo qua ban cu nhat de luon uu tien du lieu moi nhat */
    if (xQueueSend(s_queue, &s_enqueue_buf, 0) != pdTRUE) {
        (void)xQueueReceive(s_queue, &s_drop_buf, 0);
        return xQueueSend(s_queue, &s_enqueue_buf, 0) == pdTRUE;
    }
    return true;
}
