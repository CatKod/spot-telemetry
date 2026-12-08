/**
 * @file port_mqtt.c
 * @brief MQTT client (esp-mqtt) + Wi-Fi STA cho ESP32-S3.
 *
 * Thong tin cau hinh doc tu NVS namespace `spot`:
 *   wifi_ssid, wifi_pass, mqtt_uri, mqtt_user, mqtt_pass, topic_prefix
 *
 * Neu thieu bat ky truong nao, cac ham publish tra false va gateway van chay
 * offline (dieu khien cong, hien thi man hinh) — day la yeu cau de demo khong
 * can mang.
 *
 * TLS: khong bat. Broker du kien la Mosquitto noi bo o `mqtt://`; khi trien
 * khai that phai chuyen sang `mqtts://` va nhung CA (ngoai pham vi hom nay,
 * xem PLAN-HARDWARE-INTEGRATION.md muc 6).
 */

#include "port_mqtt.h"

#include <stdio.h>
#include <string.h>

#include "esp_event.h"
#include "esp_log.h"
#include "esp_netif.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "mqtt_client.h"
#include "nvs.h"
#include "nvs_flash.h"

#include "gateway_pins.h"

#define TAG "port_mqtt"

#define CFG_NS "spot"
/*
 * SSID toi da 32 byte va password 64 byte theo chuan Wi-Fi. MQTT URI va chuoi
 * topic thoai mai hon nhung giu cung kich thuoc de 1 buffer duyet toan bo.
 */
#define CFG_SSID_MAX 33
#define CFG_PASS_MAX 65
#define CFG_STR_MAX 128

typedef struct {
    char wifi_ssid[CFG_SSID_MAX];
    char wifi_pass[CFG_PASS_MAX];
    char mqtt_uri[CFG_STR_MAX];
    char mqtt_user[CFG_STR_MAX];
    char mqtt_pass[CFG_STR_MAX];
    char topic_prefix[CFG_STR_MAX];
} gateway_config_t;

static gateway_config_t s_cfg;
static bool s_cfg_loaded;

static esp_mqtt_client_handle_t s_client;
static volatile bool s_connected;
static volatile bool s_wifi_up;

static QueueHandle_t s_cmd_queue;

/* ---- Cau hinh tu NVS ---------------------------------------------------- */

static bool read_str(nvs_handle_t h, const char *key, char *out, size_t out_len) {
    size_t len = out_len;
    if (nvs_get_str(h, key, out, &len) != ESP_OK) {
        out[0] = '\0';
        return false;
    }
    return out[0] != '\0';
}

static bool load_config(void) {
    if (s_cfg_loaded) {
        return true;
    }
    nvs_handle_t h;
    if (nvs_open(CFG_NS, NVS_READONLY, &h) != ESP_OK) {
        ESP_LOGW(TAG, "chua co namespace '%s' trong NVS", CFG_NS);
        return false;
    }

    bool ok = true;
    ok &= read_str(h, "wifi_ssid", s_cfg.wifi_ssid, sizeof(s_cfg.wifi_ssid));
    (void)read_str(h, "wifi_pass", s_cfg.wifi_pass, sizeof(s_cfg.wifi_pass));
    ok &= read_str(h, "mqtt_uri", s_cfg.mqtt_uri, sizeof(s_cfg.mqtt_uri));
    (void)read_str(h, "mqtt_user", s_cfg.mqtt_user, sizeof(s_cfg.mqtt_user));
    (void)read_str(h, "mqtt_pass", s_cfg.mqtt_pass, sizeof(s_cfg.mqtt_pass));
    if (!read_str(h, "topic_prefix", s_cfg.topic_prefix, sizeof(s_cfg.topic_prefix))) {
        /* Mac dinh khop voi `MQTT_TOPIC_PREFIX` cua services/mqtt-bridge. */
        (void)snprintf(s_cfg.topic_prefix, sizeof(s_cfg.topic_prefix), "spot");
    }
    nvs_close(h);

    s_cfg_loaded = ok;
    if (!ok) {
        ESP_LOGW(TAG, "thieu wifi_ssid hoac mqtt_uri -> chay offline");
    }
    return ok;
}

/* ---- Wi-Fi -------------------------------------------------------------- */

static void wifi_event_handler(void *arg, esp_event_base_t base, int32_t id, void *data) {
    (void)arg;
    (void)data;
    if (base == WIFI_EVENT && id == WIFI_EVENT_STA_START) {
        esp_wifi_connect();
    } else if (base == WIFI_EVENT && id == WIFI_EVENT_STA_DISCONNECTED) {
        s_wifi_up = false;
        ESP_LOGW(TAG, "mat Wi-Fi, thu lai sau 2 s");
        vTaskDelay(pdMS_TO_TICKS(2000));
        esp_wifi_connect();
    } else if (base == IP_EVENT && id == IP_EVENT_STA_GOT_IP) {
        s_wifi_up = true;
        ESP_LOGI(TAG, "Wi-Fi co IP");
    }
}

bool app_wifi_connect(void) {
    if (!load_config()) {
        return false;
    }

    ESP_ERROR_CHECK(esp_netif_init());
    ESP_ERROR_CHECK(esp_event_loop_create_default());
    esp_netif_create_default_wifi_sta();

    wifi_init_config_t init_cfg = WIFI_INIT_CONFIG_DEFAULT();
    ESP_ERROR_CHECK(esp_wifi_init(&init_cfg));

    ESP_ERROR_CHECK(esp_event_handler_instance_register(WIFI_EVENT, ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler, NULL, NULL));
    ESP_ERROR_CHECK(esp_event_handler_instance_register(IP_EVENT, IP_EVENT_STA_GOT_IP,
                                                        &wifi_event_handler, NULL, NULL));

    wifi_config_t wifi_cfg = {0};
    (void)memcpy(wifi_cfg.sta.ssid, s_cfg.wifi_ssid,
                 strnlen(s_cfg.wifi_ssid, sizeof(wifi_cfg.sta.ssid) - 1));
    (void)memcpy(wifi_cfg.sta.password, s_cfg.wifi_pass,
                 strnlen(s_cfg.wifi_pass, sizeof(wifi_cfg.sta.password) - 1));
    /* WPA2 + WPA3 transition; router cu van dung duoc. */
    wifi_cfg.sta.threshold.authmode = WIFI_AUTH_WPA2_PSK;

    ESP_ERROR_CHECK(esp_wifi_set_mode(WIFI_MODE_STA));
    ESP_ERROR_CHECK(esp_wifi_set_config(WIFI_IF_STA, &wifi_cfg));
    ESP_ERROR_CHECK(esp_wifi_start());
    return true;
}

bool app_wifi_connected(void) { return s_wifi_up; }

int app_wifi_rssi(void) {
    if (!s_wifi_up) {
        return 0;
    }
    wifi_ap_record_t ap;
    if (esp_wifi_sta_get_ap_info(&ap) != ESP_OK) {
        return 0;
    }
    return ap.rssi;
}

/* ---- MQTT --------------------------------------------------------------- */

static void mqtt_event_handler(void *args, esp_event_base_t base, int32_t id, void *data) {
    (void)args;
    (void)base;
    esp_mqtt_event_handle_t event = (esp_mqtt_event_handle_t)data;

    switch ((esp_mqtt_event_id_t)id) {
        case MQTT_EVENT_CONNECTED: {
            s_connected = true;
            char topic[192];
            (void)snprintf(topic, sizeof(topic), "%s/gate/command", s_cfg.topic_prefix);
            esp_mqtt_client_subscribe(s_client, topic, 1);
            ESP_LOGI(TAG, "MQTT da ket noi, subscribe %s", topic);
            break;
        }
        case MQTT_EVENT_DISCONNECTED:
            s_connected = false;
            ESP_LOGW(TAG, "MQTT mat ket noi");
            break;
        case MQTT_EVENT_DATA: {
            /*
             * So sanh topic de khong nham voi cac topic khac sau nay. Event
             * chi cho `topic` voi do dai `topic_len`, khong null-terminated.
             */
            char topic[192];
            if (event->topic_len >= (int)sizeof(topic)) {
                break;
            }
            memcpy(topic, event->topic, (size_t)event->topic_len);
            topic[event->topic_len] = '\0';

            char expected[192];
            (void)snprintf(expected, sizeof(expected), "%s/gate/command",
                           s_cfg.topic_prefix);
            if (strcmp(topic, expected) != 0) {
                break;
            }

            mqtt_gate_command_t cmd;
            memset(&cmd, 0, sizeof(cmd));

            /*
             * Parse bang tay: payload rat nho va dang tin cay hon keo theo
             * cJSON chi de doc 3 truong.
             */
            const char *p = event->data;
            if (p != NULL) {
                const char *id_pos = strstr(p, "\"command_id\"");
                const char *act_pos = strstr(p, "\"action\"");
                if (id_pos != NULL && act_pos != NULL) {
                    const char *q1 = strchr(id_pos, ':');
                    const char *q2 = strchr(act_pos, ':');
                    if (q1 != NULL && q2 != NULL) {
                        q1 = strchr(q1, '"');
                        q2 = strchr(q2, '"');
                        if (q1 != NULL && q2 != NULL) {
                            q1++;
                            q2++;
                            const char *e1 = strchr(q1, '"');
                            const char *e2 = strchr(q2, '"');
                            if (e1 != NULL && e2 != NULL) {
                                size_t l1 = (size_t)(e1 - q1);
                                size_t l2 = (size_t)(e2 - q2);
                                if (l1 < sizeof(cmd.command_id) && l2 < sizeof(cmd.action)) {
                                    memcpy(cmd.command_id, q1, l1);
                                    memcpy(cmd.action, q2, l2);
                                    (void)xQueueSend(s_cmd_queue, &cmd, 0);
                                }
                            }
                        }
                    }
                }
            }
            break;
        }
        default:
            break;
    }
}

void port_mqtt_start(void) {
    if (!load_config()) {
        return;
    }
    if (s_cmd_queue == NULL) {
        s_cmd_queue = xQueueCreate(8, sizeof(mqtt_gate_command_t));
    }

    esp_mqtt_client_config_t cfg = {0};
    cfg.broker.address.uri = s_cfg.mqtt_uri;
    if (s_cfg.mqtt_user[0] != '\0') {
        cfg.credentials.username = s_cfg.mqtt_user;
        cfg.credentials.authentication.password = s_cfg.mqtt_pass;
    }
    cfg.session.keepalive = 30;
    cfg.network.reconnect_timeout_ms = 5000;

    s_client = esp_mqtt_client_init(&cfg);
    if (s_client == NULL) {
        ESP_LOGE(TAG, "khong tao duoc MQTT client");
        return;
    }
    esp_mqtt_client_register_event(s_client, ESP_EVENT_ANY_ID, mqtt_event_handler, NULL);
    esp_mqtt_client_start(s_client);
}

bool port_mqtt_connected(void) { return s_connected; }

static bool publish(const char *suffix, const char *payload, int qos, bool retain) {
    if (!s_connected || s_client == NULL) {
        return false;
    }
    char topic[192];
    (void)snprintf(topic, sizeof(topic), "%s/%s", s_cfg.topic_prefix, suffix);
    return esp_mqtt_client_publish(s_client, topic, payload, 0, qos, retain ? 1 : 0) >= 0;
}

bool port_mqtt_publish_slots(const char *mask, int free_count) {
    if (mask == NULL) {
        return false;
    }
    /*
     * Dung lai dinh dang cua contracts/mqtt-topics/slots.schema.json. Truong
     * `ts` la giay, `full` bat buoc khi free_count = 0.
     */
    char payload[512];
    int n = snprintf(payload, sizeof(payload),
                     "{\"ts\":%ld,\"free_count\":%d,\"full\":%s,\"slots\":[",
                     (long)(xTaskGetTickCount() / configTICK_RATE_HZ), free_count,
                     free_count == 0 ? "true" : "false");
    if (n < 0 || (size_t)n >= sizeof(payload)) {
        return false;
    }
    for (int i = 0; i < 10; i++) {
        int written = snprintf(payload + n, sizeof(payload) - (size_t)n,
                               "%s{\"slot\":%d,\"occupied\":%s}", i == 0 ? "" : ",", i + 1,
                               mask[i] == '1' ? "true" : "false");
        if (written < 0 || (size_t)(n + written) >= sizeof(payload)) {
            return false;
        }
        n += written;
    }
    int written = snprintf(payload + n, sizeof(payload) - (size_t)n, "]}");
    if (written < 0) {
        return false;
    }
    return publish("slots/state", payload, 1, true);
}

bool port_mqtt_publish_gate_event(const char *direction, const char *rfid_uid,
                                  const char *plate, float plate_confidence, const char *action,
                                  const char *session_id) {
    char payload[512];
    char plate_json[64];
    if (plate == NULL || plate[0] == '\0') {
        (void)snprintf(plate_json, sizeof(plate_json), "null");
    } else {
        (void)snprintf(plate_json, sizeof(plate_json), "\"%s\"", plate);
    }

    int n = snprintf(payload, sizeof(payload),
                     "{\"ts\":%ld,\"direction\":\"%s\",\"rfid_uid\":\"%s\",\"plate\":%s,"
                     "\"plate_confidence\":%.2f,\"action_taken\":\"%s\",\"image_url\":null,"
                     "\"session_id\":%s}",
                     (long)(xTaskGetTickCount() / configTICK_RATE_HZ), direction,
                     rfid_uid != NULL ? rfid_uid : "", plate_json, (double)plate_confidence,
                     action,
                     (session_id != NULL && session_id[0] != '\0') ? "TEMP_ID" : "null");
    if (n < 0 || (size_t)n >= sizeof(payload)) {
        return false;
    }

    /*
     * session_id phai la UUID hoac null. Voi TEMP_ID (khong co session that) ta
     * thay bang null de contract khong bi vi pham.
     */
    if (session_id == NULL || session_id[0] == '\0') {
        char *pos = strstr(payload, "\"TEMP_ID\"");
        if (pos != NULL) {
            memcpy(pos, "null   ", 7);
        }
    }

    return publish("gate/event", payload, 1, false);
}

bool port_mqtt_publish_heartbeat(int gateway_rssi, bool h7_online, bool cam_online,
                                 bool p4_online) {
    char payload[384];
    int n = snprintf(payload, sizeof(payload),
                     "{\"ts\":%ld,\"gateway_rssi\":%d,\"nodes\":{"
                     "\"esp32-s3\":{\"online\":true},"
                     "\"stm32h7\":{\"online\":%s},"
                     "\"esp32-cam\":{\"online\":%s},"
                     "\"esp32-p4\":{\"online\":%s}}}",
                     (long)(xTaskGetTickCount() / configTICK_RATE_HZ), gateway_rssi,
                     h7_online ? "true" : "false", cam_online ? "true" : "false",
                     p4_online ? "true" : "false");
    if (n < 0 || (size_t)n >= sizeof(payload)) {
        return false;
    }
    return publish("devices/heartbeat", payload, 0, true);
}

bool port_mqtt_poll_command(mqtt_gate_command_t *out) {
    if (out == NULL || s_cmd_queue == NULL) {
        return false;
    }
    return xQueueReceive(s_cmd_queue, out, 0) == pdTRUE;
}
