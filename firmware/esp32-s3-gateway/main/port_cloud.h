/**
 * @file port_cloud.h
 * @brief Day telemetry truc tiep tu ESP32-S3 len Supabase Edge Function qua HTTPS
 *        (chay 24/7 khong can services/mqtt-bridge tren may tinh).
 *
 * Moi ham deu non-blocking: chi day JSON vao FreeRTOS queue de task `cloud_tx`
 * gui HTTPS o nen, khong lam tre luong UART / RFID / Servo / MQTT.
 */
#ifndef PORT_CLOUD_H
#define PORT_CLOUD_H

#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Khoi tao queue + task `cloud_tx` (goi 1 lan sau khi Wi-Fi khoi dong). */
void port_cloud_start(void);

/**
 * Day 1 su kien len queue de gui HTTPS POST toi `ingest-telemetry`.
 *
 * @param type         "slots" | "heartbeat" | "gate_event"
 * @param payload_json Chuoi JSON nguyen ban cua payload (da hop le).
 */
bool port_cloud_enqueue(const char *type, const char *payload_json);

#ifdef __cplusplus
}
#endif

#endif /* PORT_CLOUD_H */
