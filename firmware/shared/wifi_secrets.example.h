/**
 * @file wifi_secrets.example.h
 * @brief MAU cau hinh Wi-Fi 2 mang uu tien. Copy file nay thanh
 *        `wifi_secrets.local.h` (da bi .gitignore loai) roi dien SSID/password
 *        THAT cua ban.
 *
 * VI SAO PHAI TACH: repo nay la PUBLIC. Commit mat khau Wi-Fi that len do la
 * ro ri tai khoan mang cho bat ky ai clone ve. `wifi_secrets.local.h` khong
 * bao gio duoc commit (xem `.gitignore`: `wifi_secrets.local.h`).
 *
 * HAI MANG UU TIEN:
 *   slot 0  mang chinh        — thu truoc neu NVS chua nho gi
 *   slot 1  mang du phong     — SSID CO THE chi la mot ky tu ("."), van hop le
 *
 * Firmware thu slot da nho trong NVS (`wifi_pref/last_idx`) truoc, roi den
 * slot con lai, cuoi cung moi bat SoftAP du phong (`SpotTelemetry-CAM` /
 * `SpotTelemetry-S3` tai 192.168.4.1). Xem `firmware/shared/wifi_select.h`.
 *
 * KHONG dien SSID rong cho ca hai slot: khi do thiet bi di thang vao SoftAP va
 * se khong bao gio vao LAN.
 */
#ifndef WIFI_SECRETS_LOCAL_H
#define WIFI_SECRETS_LOCAL_H

/* ---- Slot 0: mang chinh ------------------------------------------------ */
#define SPOT_WIFI_0_SSID "..."
#define SPOT_WIFI_0_PASS "..."

/* ---- Slot 1: mang du phong (SSID 1 ky tu van hop le) ------------------- */
#define SPOT_WIFI_1_SSID "..."
#define SPOT_WIFI_1_PASS "..."

/* ---- SoftAP du phong khi ca hai mang STA that bai ---------------------- */
/* Password >= 8 ky tu de bat WPA2; de "" neu muon AP mo (khong khuyen). */
#define SPOT_WIFI_AP_PASS "spot12345"

#endif /* WIFI_SECRETS_LOCAL_H */
