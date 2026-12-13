/**
 * @file cam_web.h
 * @brief HTTP server cua ESP32-CAM: Stream + Debug Online + Wi-Fi OTA.
 *
 * Endpoint (port 80):
 *   GET  /            trang HTML: stream, chup mau, Test OCR, Flash, Debug, OTA
 *   GET  /health      JSON suc khoe node (uptime, RSSI, heap, PSRAM, reset)
 *   GET  /logs        ring-buffer log trong RAM (doc online, khong can UART)
 *   GET  /ocr         chay 2-Pass OCR tren khung hien tai
 *   GET  /capture     anh JPEG mau
 *   GET  /flash?on=N  bat/tat Flash LED GPIO4 thu cong
 *   GET  /config      doi do phan giai / target FPS
 *   POST /ota         nap firmware .bin qua Wi-Fi (OTA)
 *
 * Port 81: GET /stream  MJPEG live stream.
 *
 * VI SAO CO ENDPOINT OTA: board AI-Thinker khong co auto-flash qua USB, nen
 * moi lan doi firmware phai rut cap va bam nut. `/ota` la duong duy nhat de
 * cap nhat firmware tren board da lap trong mo hinh.
 */
#ifndef CAM_WEB_H
#define CAM_WEB_H

#include <stdbool.h>

#include "cam_ocr_engine.h"

#ifdef __cplusplus
extern "C" {
#endif

/** Bat hook ghi log vao ring-buffer RAM de xem qua `/logs` khong can UART. */
void cam_web_init_log_hook(void);

/**
 * Khoi dong ca hai HTTP server (80 web/OTA, 81 stream).
 * Goi SAU khi camera va Wi-Fi da san sang.
 *
 * @return true neu server port 80 len duoc.
 */
bool cam_web_start_servers(void);

/** True neu dang trong qua trinh nhan OTA (stream/OCR phai nhuong). */
bool cam_web_ota_in_progress(void);

/** True khi HTTP server port 80 (web + OTA) da len thanh cong. */
bool cam_web_started(void);

#ifdef __cplusplus
}
#endif

#endif /* CAM_WEB_H */
