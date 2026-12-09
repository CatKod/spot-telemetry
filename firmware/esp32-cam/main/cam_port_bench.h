/**
 * @file cam_port_bench.h
 * @brief Che do bench: ESP32-CAM tu phat Wi-Fi AP + HTTP server de kiem tra
 *        mot minh, khong can ESP32-S3.
 *
 * Ly do ton tai: binh thuong node CAM chi cho lenh `capture` tu S3 qua
 * ESP-NOW/UART. Khi chua co S3, nap firmware xong board se im lang — khong
 * xem duoc anh, khong biet chat luong anh, khong biet co brownout hay khong.
 *
 * Che do nay (bat qua menuconfig) mo mot web server nho de:
 *   GET /            -> trang HTML co nut chup anh
 *   GET /health      -> JSON suc khoe node (cam_health.c)
 *   GET /capture?flash=0|1 -> tra ve anh JPEG that
 *
 * No KHONG thay the duong ESP-NOW/UART: khi tat bench hoac khi co S3 thi
 * app_cam van chay nhu cu. Xem app_cam.c de biet thu tu uu tien.
 */
#ifndef CAM_PORT_BENCH_H
#define CAM_PORT_BENCH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#include "cam_health.h"

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Phat Wi-Fi AP va bat HTTP server (non-blocking).
 *
 * SSID/password lay tu menuconfig (`CONFIG_CAM_BENCH_SSID` / `_PASSWORD`).
 * Goi sau khi camera da khoi tao de /health doc duoc so lieu that.
 *
 * @return true neu AP + server da chay.
 */
bool cam_port_bench_start(void);

/** Dung AP va HTTP server. */
void cam_port_bench_stop(void);

/** True neu bench dang chay. */
bool cam_port_bench_active(void);

/**
 * Dien cac truong phan cung cua `h` ma chi adapter moi biet (reset reason,
 * PSRAM, heap). Cac truong dem khung anh do app_cam truyen vao.
 *
 * Tach khoi cam_health.c de phan dinh dang giu duoc tinh portable.
 */
void cam_port_bench_fill_health(cam_health_t *h, uint32_t frames_ok, uint32_t frames_fail,
                                uint32_t uptime_sec);

#ifdef __cplusplus
}
#endif

#endif /* CAM_PORT_BENCH_H */
