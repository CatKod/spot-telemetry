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
#include "sdkconfig.h"

#include "gateway_pins.h"
#include "port_cloud.h"
#include "spot_secrets.h"
#include "wifi_mgr.h"

#define TAG "port_mqtt"

/*
 * SoftAP du phong cua gateway. Mang STA nam trong `wifi_secrets.local.h`
 * (bi .gitignore loai) — xem `wifi_secrets.example.h`.
 */
#ifndef CONFIG_GW_AP_SSID
#define CONFIG_GW_AP_SSID "SpotTelemetry-S3"
#endif
#ifndef CONFIG_GW_AP_PASS
#define CONFIG_GW_AP_PASS "spots3182"
#endif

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

/**
 * Doc cau hinh MQTT: NVS namespace `spot` truoc, roi den header
 * `spot_secrets.local.h` (xem `spot_secrets.h`).
 *
 * VI SAO CAN CA HAI: NVS la duong cho phep doi cau hinh ma khong phai build
 * lai (board da provision tu truoc van chay dung). Header la duong de mot board
 * MOI chay duoc ngay sau khi nap firmware, khong can buoc "provision NVS"
 * rieng — tren board khong co duong USB ra may tinh thi buoc do de bi quen.
 */
static bool load_config(void) {
    if (s_cfg_loaded) {
        return true;
    }

    bool nvs_ok = false;
    nvs_handle_t h;
    if (nvs_open(CFG_NS, NVS_READONLY, &h) == ESP_OK) {
        (void)read_str(h, "wifi_ssid", s_cfg.wifi_ssid, sizeof(s_cfg.wifi_ssid));
        (void)read_str(h, "wifi_pass", s_cfg.wifi_pass, sizeof(s_cfg.wifi_pass));
        nvs_ok = read_str(h, "mqtt_uri", s_cfg.mqtt_uri, sizeof(s_cfg.mqtt_uri));
        (void)read_str(h, "mqtt_user", s_cfg.mqtt_user, sizeof(s_cfg.mqtt_user));
        (void)read_str(h, "mqtt_pass", s_cfg.mqtt_pass, sizeof(s_cfg.mqtt_pass));
        if (!read_str(h, "topic_prefix", s_cfg.topic_prefix, sizeof(s_cfg.topic_prefix))) {
            s_cfg.topic_prefix[0] = '\0';
        }
        nvs_close(h);
    } else {
        ESP_LOGI(TAG, "chua co namespace '%s' trong NVS", CFG_NS);
    }

    if (nvs_ok) {
        ESP_LOGI(TAG, "cau hinh MQTT tu NVS namespace '%s'", CFG_NS);
        s_cfg_loaded = true;
        return true;
    }

#if SPOT_MQTT_ENABLED
    /* NVS trong (board moi / sau erase-flash) -> header compile-time. */
    (void)snprintf(s_cfg.mqtt_uri, sizeof(s_cfg.mqtt_uri), "%s", SPOT_MQTT_URI);
    (void)snprintf(s_cfg.mqtt_user, sizeof(s_cfg.mqtt_user), "%s", SPOT_MQTT_USER);
    (void)snprintf(s_cfg.mqtt_pass, sizeof(s_cfg.mqtt_pass), "%s", SPOT_MQTT_PASS);
    (void)snprintf(s_cfg.topic_prefix, sizeof(s_cfg.topic_prefix), "%s",
                   SPOT_MQTT_TOPIC_PREFIX);
    ESP_LOGI(TAG, "cau hinh MQTT tu %s (prefix '%s')", SPOT_SECRETS_SOURCE,
             s_cfg.topic_prefix);
    s_cfg_loaded = true;
    return true;
#else
    ESP_LOGW(TAG, "NVS trong va SPOT_MQTT_ENABLED=0 -> chay offline");
    return false;
#endif
}

/* ---- Wi-Fi -------------------------------------------------------------- */

/*
 * Wi-Fi KHONG con hand-rolled o day: ca hai firmware dung chung
 * `firmware/shared/wifi_mgr.c` (thu 2 mang uu tien, ghi NVS `last_idx`, roi ve
 * SoftAP du phong). Ban cu cua file nay giu SSID/password trong NVS namespace
 * `spot` va chi biet MOT mang — doi mot slot la phai nap lai NVS bang tay, va
 * khong co duong lui khi router chet.
 *
 * `app_wifi_connect()` chi con la cai vo mong cho `wifi_mgr_start()` de
 * `main.c` khong phai doi.
 */
bool app_wifi_connect(void) {
    if (!load_config()) {
        /*
         * Van thu Wi-Fi: danh sach mang den tu `wifi_secrets.local.h` chu
         * khong tu NVS, nen thieu MQTT config khong co nghia la thieu Wi-Fi.
         */
        ESP_LOGW(TAG, "thieu cau hinh MQTT trong NVS — van thu Wi-Fi tu header");
    }

    wifi_mgr_result_t res;
    wifi_mgr_start(CONFIG_GW_AP_SSID, CONFIG_GW_AP_PASS, &res);
    s_wifi_up = res.sta;
    if (res.sta) {
        ESP_LOGI(TAG, "Wi-Fi OK: '%s' (slot %d) IP=%s%s", res.ssid, res.slot, res.ip,
                 res.nvs_written ? " [da ghi NVS last_idx]" : "");
    } else if (res.ok) {
        ESP_LOGW(TAG, "chi co SoftAP '%s' IP=%s — MQTT se thu lai khi STA vao duoc",
                 CONFIG_GW_AP_SSID, res.ip);
    } else {
        ESP_LOGE(TAG, "khong co mang nao dung duoc");
    }
    /*
     * Tra true khi radio DA CHAY (STA hoac APSTA), khong phai khi co IP trong
     * LAN: ESP-NOW va MQTT client van phai duoc khoi tao o che do APSTA de tu
     * phuc hoi ngay khi router tro lai, thay vi phai reboot board.
     */
    return res.ok;
}

bool app_wifi_connected(void) { return s_wifi_up; }

int app_wifi_rssi(void) { return wifi_mgr_rssi(); }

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
    /* Luon bat HTTPS ingest de dong bo thang Supabase ngay ca khi khong co mqtt-bridge */
    port_cloud_start();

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
    (void)port_cloud_enqueue("slots", payload);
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

    (void)port_cloud_enqueue("gate_event", payload);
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
    (void)port_cloud_enqueue("heartbeat", payload);
    return publish("devices/heartbeat", payload, 0, true);
}

bool port_mqtt_poll_command(mqtt_gate_command_t *out) {
    if (out == NULL || s_cmd_queue == NULL) {
        return false;
    }
    return xQueueReceive(s_cmd_queue, out, 0) == pdTRUE;
}
