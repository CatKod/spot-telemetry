/**
 * @file spot_secrets.h
 * @brief Chon header cau hinh MQTT: uu tien `spot_secrets.local.h` (that, bi
 *        .gitignore loai), lui ve `spot_secrets.example.h` (mau, da commit).
 *
 * Cung ly do voi `wifi_secrets.h`: may khac clone repo ve ma chua dien thi van
 * build duoc, chi la MQTT tat (`SPOT_MQTT_ENABLED 0` o ban mau).
 */
#ifndef SPOT_SECRETS_H
#define SPOT_SECRETS_H

#if defined(__has_include)
#if __has_include("spot_secrets.local.h")
#include "spot_secrets.local.h"
#define SPOT_SECRETS_SOURCE "spot_secrets.local.h"
#else
#include "spot_secrets.example.h"
#define SPOT_SECRETS_SOURCE "spot_secrets.example.h"
#endif
#else
#include "spot_secrets.example.h"
#define SPOT_SECRETS_SOURCE "spot_secrets.example.h"
#endif

#endif /* SPOT_SECRETS_H */
