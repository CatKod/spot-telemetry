#pragma once

#include <stdbool.h>
#include <stddef.h>

/**
 * Khoi tao Wi-Fi cho ESP32-CAM.
 * Thu ket noi STA neu CONFIG_EDGE_CAM_WIFI_SSID khac rong (cho toi da 10s).
 * Neu khong co SSID hoac ket noi that bai -> tu dong bat SoftAP fallback.
 *
 * @param out_ip   Buffer nhan dia chi IP (VD "192.168.1.50" hoac "192.168.4.1").
 * @param out_len  Kich thuoc buffer out_ip.
 * @return true neu da san sang mang (STA hoac AP).
 */
bool wifi_mgr_start(char *out_ip, size_t out_len);
