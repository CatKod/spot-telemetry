/**
 * @file spot_secrets.example.h
 * @brief MAU cau hinh MQTT + topic cua gateway. Copy file nay thanh
 *        `spot_secrets.local.h` (da bi .gitignore loai) roi dien gia tri THAT.
 *
 * VI SAO CAN: truoc day gateway chi doc cau hinh MQTT tu NVS namespace `spot`,
 * nghia la moi board phai duoc "provision" that (nap mot image NVS rieng hoac
 * go qua console) truoc khi no publish duoc gi. Tren board khong co duong USB
 * ra may tinh nhu S3 cua phong demo, buoc do bien mot lan nap firmware thanh
 * hai buoc va de quen.
 *
 * Thu tu uu tien khi boot (xem `port_mqtt.c:load_config`):
 *   1. NVS namespace `spot` — neu co, dung (cho phep doi cau hinh khong can
 *      build lai, va la duong tuong thich nguoc cho board da provision).
 *   2. Header nay — dung khi NVS trong (board moi, hoac sau `erase-flash`).
 *
 * `SPOT_MQTT_ENABLED 0` = tat han MQTT (che do demo offline).
 */
#ifndef SPOT_SECRETS_LOCAL_H
#define SPOT_SECRETS_LOCAL_H

/* 1 = dung MQTT, 0 = chay offline (van dieu khien cong + hien thi man hinh). */
#define SPOT_MQTT_ENABLED 1

/* URI broker. `mqtt://` cho broker khong TLS; `mqtts://` khi co CA nhung. */
#define SPOT_MQTT_URI "mqtt://mqtt.example.com:1883"
#define SPOT_MQTT_USER "..."
#define SPOT_MQTT_PASS "..."

/* Prefix topic. Phai khop `MQTT_TOPIC_PREFIX` cua services/mqtt-bridge. */
#define SPOT_MQTT_TOPIC_PREFIX "spot-telemetry"

/* Day HTTPS truc tiep len Supabase Edge Function (khong can mqtt-bridge).
 * Dien gia tri THAT vao `spot_secrets.local.h` (bi .gitignore loai). */
#define SPOT_CLOUD_ENABLED 0
#define SPOT_CLOUD_INGEST_URL "https://<project-ref>.supabase.co/functions/v1/ingest-telemetry"
#define SPOT_CLOUD_API_KEY ""

#endif /* SPOT_SECRETS_LOCAL_H */
