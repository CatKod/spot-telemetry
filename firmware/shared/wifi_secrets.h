/**
 * @file wifi_secrets.h
 * @brief Chon header cau hinh Wi-Fi: uu tien `wifi_secrets.local.h` (that, bi
 *        .gitignore loai) va lui ve `wifi_secrets.example.h` (mau, da commit).
 *
 * Nho vay: may nguoi dung co file that thi build ra firmware dung mang that;
 * may khac clone ve ma chua dien thi van build duoc (ra firmware "chua cau
 * hinh Wi-Fi", tu dong vao SoftAP) thay vi vo o buoc CMake.
 */
#ifndef WIFI_SECRETS_H
#define WIFI_SECRETS_H

#if defined(__has_include)
#if __has_include("wifi_secrets.local.h")
#include "wifi_secrets.local.h"
#define SPOT_WIFI_SECRETS_SOURCE "wifi_secrets.local.h"
#else
#include "wifi_secrets.example.h"
#define SPOT_WIFI_SECRETS_SOURCE "wifi_secrets.example.h"
#endif
#else
#include "wifi_secrets.example.h"
#define SPOT_WIFI_SECRETS_SOURCE "wifi_secrets.example.h"
#endif

#endif /* WIFI_SECRETS_H */
