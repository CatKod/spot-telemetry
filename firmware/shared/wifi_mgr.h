/**
 * @file wifi_mgr.h
 * @brief Lop ESP-IDF bao quanh `wifi_select` (state machine thuan C): thu 2 mang
 *        uu tien, ghi nho `last_idx` vao NVS, roi ve SoftAP du phong.
 *
 * Dung chung cho `esp32-cam` va `esp32-s3-gateway`. File nay la ban ESP-IDF cua
 * `firmware/shared/wifi_select.c`; phan quyet dinh (thu tu, clamp, co ghi NVS
 * khong) nam trong module thuan kia va da co unit test host.
 *
 * THU TU KHOI TAO: goi `wifi_mgr_start()` MOT lan duy nhat, sau `nvs_flash_init`
 * va sau khi da prealloc moi bo nho lon (ESP32-CAM: arena OCR 108 KB). Khong ai
 * khac duoc goi `esp_wifi_init()`.
 */
#ifndef WIFI_MGR_H
#define WIFI_MGR_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

typedef enum {
    WIFI_MGR_MODE_NONE = 0,
    WIFI_MGR_MODE_STA,   /**< Da vao LAN. */
    WIFI_MGR_MODE_APSTA, /**< STA hong ca 2 mang -> SoftAP du phong dang bat. */
} wifi_mgr_mode_t;

/** Ket qua mot lan khoi tao. */
typedef struct {
    bool ok;             /**< true = co mang dung duoc (STA hoac SoftAP). */
    bool sta;            /**< true = da vao LAN (co IP). */
    int slot;            /**< Slot mang vua vao (0/1), -1 neu chi SoftAP. */
    char ip[20];         /**< IP STA, hoac "192.168.4.1" khi chi co SoftAP. */
    char ssid[33];       /**< SSID dang dung (rong khi chi co SoftAP). */
    bool nvs_written;    /**< true neu lan nay co ghi `last_idx`. */
} wifi_mgr_result_t;

/**
 * Khoi tao radio, thu lan luot cac mang theo thu tu `wifi_select` quyet dinh,
 * ghi NVS khi can, roi (neu can) bat SoftAP `ap_ssid` / `ap_pass`.
 *
 * @param ap_ssid  Ten SoftAP du phong (VD "SpotTelemetry-CAM").
 * @param ap_pass  Password SoftAP (>= 8 ky tu de co WPA2, "" = mo).
 * @param out      Ket qua; khong duoc NULL.
 */
void wifi_mgr_start(const char *ap_ssid, const char *ap_pass, wifi_mgr_result_t *out);

wifi_mgr_mode_t wifi_mgr_mode(void);

/** Kenh radio hien tai (0 = chua bat). ESP-NOW phai dung chinh kenh nay. */
uint8_t wifi_mgr_channel(void);

/** RSSI AP dang ket noi (0 neu khong o STA). */
int8_t wifi_mgr_rssi(void);

/** SSID dang ket noi (chuoi rong neu khong o STA). */
const char *wifi_mgr_ssid(void);

/** Dia chi IP hien tai (STA IP hoac "192.168.4.1" khi o SoftAP). */
const char *wifi_mgr_ip(void);

/** Slot vua vao duoc (0/1), -1 neu chua/khong vao duoc mang nao. */
int wifi_mgr_slot(void);

#ifdef __cplusplus
}
#endif

#endif /* WIFI_MGR_H */
