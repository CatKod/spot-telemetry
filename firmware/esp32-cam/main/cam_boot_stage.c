/**
 * @file cam_boot_stage.c
 * @brief Ghi/ doc checkpoint giai doan boot trong NVS (xem cam_boot_stage.h).
 */

#include "cam_boot_stage.h"

#include <stdint.h>

#include "esp_log.h"
#include "nvs.h"

static const char *TAG = "cam_boot_stage";
static const char *NS = "cam_dbg";
static const char *KEY = "boot_stage";

void cam_boot_stage(uint32_t stage) {
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    /* Khong ESP_LOGE: mot lan ghi stage that bai khong duoc lam dung boot. */
    if (nvs_set_u32(h, KEY, stage) == ESP_OK) {
        (void)nvs_commit(h);
    }
    nvs_close(h);
}

uint32_t cam_boot_stage_read(void) {
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) {
        return 0;
    }
    uint32_t v = 0;
    if (nvs_get_u32(h, KEY, &v) != ESP_OK) {
        v = 0;
    }
    nvs_close(h);
    return v;
}

/* Gia tri `boot_stage` cua LAN BOOT TRUOC, chup lai truoc khi bi ghi de. */
static uint32_t s_prev_stage;

void cam_boot_stage_snapshot_prev(void) {
    s_prev_stage = cam_boot_stage_read();
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READWRITE, &h) != ESP_OK) {
        return;
    }
    if (nvs_set_u32(h, "prev_stage", s_prev_stage) == ESP_OK) {
        (void)nvs_commit(h);
    }
    nvs_close(h);
}

uint32_t cam_boot_stage_prev(void) {
    if (s_prev_stage != 0) {
        return s_prev_stage;
    }
    /* Chua snapshot trong lan boot nay (probe nap truc tiep) -> doc NVS. */
    nvs_handle_t h;
    if (nvs_open(NS, NVS_READONLY, &h) != ESP_OK) {
        return 0;
    }
    uint32_t v = 0;
    if (nvs_get_u32(h, "prev_stage", &v) != ESP_OK) {
        v = 0;
    }
    nvs_close(h);
    return v;
}
