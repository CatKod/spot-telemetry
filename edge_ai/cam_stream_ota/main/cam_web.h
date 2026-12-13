#pragma once

#include <stdbool.h>

/** Khoi tao OV2640 (AI-Thinker) + den Flash GPIO4. */
bool cam_web_init_camera(void);

/**
 * Khoi dong:
 * - Web server port 80: Trang chu (/), chup anh mau (/capture), den flash (/flash), OTA (/ota)
 * - Stream server port 81: MJPEG live stream (/stream)
 */
bool cam_web_start_servers(void);
