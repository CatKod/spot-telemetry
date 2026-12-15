/**
 * @file cam_wifi.h
 * @brief Wi-Fi cho ESP32-CAM: STA (cung AP voi ESP32-S3) + SoftAP du phong.
 *
 * VI SAO PHAI KET NOI STA chu khong chi bat radio:
 *   ESP-NOW chay tren cung radio Wi-Fi va doi hoi hai dau cung kenh. Neu CAM
 *   khong ket noi AP nao thi no dung kenh mac dinh (1) va se lech kenh voi S3
 *   — S3 dang o kenh cua AP. Ket noi STA giai quyet ca hai: kenh tu dong
 *   trung, va endpoint Wi-Fi OTA (`POST /ota`) co dia chi IP on dinh trong LAN.
 *
 * Khi STA that bai (khong co AP, sai mat khau) -> bat them SoftAP
 * `SpotTelemetry-CAM` o che do APSTA: van vao duoc `http://192.168.4.1/ota` de
 * nap firmware, va STA tiep tuc thu lai de ESP-NOW tu phuc hoi.
 *
 * Danh sach mang (2 slot) nam trong `firmware/shared/wifi_secrets.local.h`.
 */
#ifndef CAM_WIFI_H
#define CAM_WIFI_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    CAM_WIFI_MODE_NONE = 0,
    CAM_WIFI_MODE_STA,     /**< Da vao LAN, kenh trung voi AP. */
    CAM_WIFI_MODE_APSTA,   /**< STA chua vao duoc, SoftAP du phong dang bat. */
} cam_wifi_mode_t;

/**
 * Khoi tao Wi-Fi: thu 2 mang uu tien (xem `firmware/shared/wifi_select.h`),
 * ghi nho mang vua vao duoc vao NVS, roi ve SoftAP du phong neu ca hai hong.
 *
 * @param out_ip   Buffer nhan IP (STA IP neu vao duoc LAN, nguoc lai "192.168.4.1").
 * @param out_len  Kich thuoc buffer.
 * @return true neu co mang dung duoc (STA hoac AP).
 */
bool cam_wifi_start(char *out_ip, size_t out_len);

/** Che do hien tai. */
cam_wifi_mode_t cam_wifi_mode(void);

/** Kenh radio hien tai (0 = chua bat). ESP-NOW phai dung chinh kenh nay. */
uint8_t cam_wifi_channel(void);

/** RSSI cua AP dang ket noi (0 neu khong o STA). */
int8_t cam_wifi_rssi(void);

/** Dia chi IP hien tai cua ESP32-CAM (STA IP hoac "192.168.4.1" khi o SoftAP). */
const char *cam_wifi_ip(void);

#ifdef __cplusplus
}
#endif

#endif /* CAM_WIFI_H */
