/**
 * @file port_mqtt.h
 * @brief MQTT client cho ESP32-S3: phat telemetry, nhan lenh tu server.
 *
 * Topic (xem contracts/mqtt-topics/):
 *   {prefix}/slots/state        S3 -> broker   retain, QoS1
 *   {prefix}/gate/event         S3 -> broker   QoS1
 *   {prefix}/devices/heartbeat  S3 -> broker   retain, QoS0
 *   {prefix}/gate/command       broker -> S3   QoS1
 */
#ifndef PORT_MQTT_H
#define PORT_MQTT_H

#include <stdbool.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Payload nhan duoc tren `gate/command`. */
typedef struct {
    char command_id[65];
    char action[20];   /**< OPEN_SERVO / CLOSE_SERVO / OVERRIDE_ALLOW */
    bool has_session;
    char session_id[40];
    char issued_by[129];
} mqtt_gate_command_t;

/** Bat MQTT (goi sau khi Wi-Fi da ket noi). */
void port_mqtt_start(void);

/** True khi da ket noi broker va subscribe xong. */
bool port_mqtt_connected(void);

/** Phat slots/state. */
bool port_mqtt_publish_slots(const char *mask, int free_count);

/** Phat gate/event. */
bool port_mqtt_publish_gate_event(const char *direction, const char *rfid_uid,
                                  const char *plate, float plate_confidence, const char *action,
                                  const char *session_id);

/** Phat devices/heartbeat. */
bool port_mqtt_publish_heartbeat(int gateway_rssi, bool h7_online, bool cam_online,
                                 bool p4_online);

/** Lay lenh moi (khong block). */
bool port_mqtt_poll_command(mqtt_gate_command_t *out);

/**
 * Cau hinh Wi-Fi STA tu NVS (namespace `spot`). Neu chua co, tra false va
 * app_gateway se chay che do "khong co mang" (van dieu khien cong duoc).
 */
bool app_wifi_connect(void);

/** True khi STA co IP. */
bool app_wifi_connected(void);

/** RSSI hien tai (dBm) hoac 0 neu chua ket noi. */
int app_wifi_rssi(void);

#ifdef __cplusplus
}
#endif

#endif /* PORT_MQTT_H */
