/**
 * @file cam_boot_stage.h
 * @brief Checkpoint giai doan boot luu trong NVS — song qua WDT/panic reboot VA
 * qua rollback ve slot cu, nen doc duoc bang firmware khac sau khi ban moi chet.
 *
 * VI SAO CAN: board AI-Thinker khong co duong USB cap cuu, nen khi mot ban OTA
 * "boot duoc nhung chet giua duong" thi bootloader tu rollback ve slot cu va
 * toan bo RAM/log cua ban moi bien mat. NVS la bo nho duy nhat con lai de tra
 * loi cau hoi "ban moi chet o buoc nao".
 *
 * Gia tri chi la mot uint32 tang dan theo thu tu khoi tao trong `app_main`:
 *   1 = vua vao app_main        6 = sau cam_link_init
 *   2 = sau nvs_flash_init      7 = sau cam_web_start_servers
 *   3 = sau prealloc arena      8 = da xac nhan OTA (mark valid) — boot thanh cong
 *   4 = sau cam_wifi_start      0 = khong co (lan boot dau / NVS trang)
 *   5 = sau camera init
 *
 * Doc tu bat ky firmware nao qua NVS key "boot_stage" (namespace "cam_dbg").
 */
#ifndef CAM_BOOT_STAGE_H
#define CAM_BOOT_STAGE_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Ghi stage vao NVS; loi NVS KHONG lam dung boot (chi log o muc debug). */
void cam_boot_stage(uint32_t stage);

/** Doc stage cua lan boot truoc (0 neu chua tung ghi). */
uint32_t cam_boot_stage_read(void);

/**
 * Luu gia tri `boot_stage` hien tai (cua LAN BOOT TRUOC) vao `prev_stage`
 * truoc khi ban than ghi de no. Goi mot lan, that som trong `app_main`.
 * Nho vay firmware "probe" toi gian van doc duoc ban day du da chet o stage nao.
 */
void cam_boot_stage_snapshot_prev(void);

/** Doc `prev_stage` — stage cuoi cung cua lan boot truoc snapshot. */
uint32_t cam_boot_stage_prev(void);

#ifdef __cplusplus
}
#endif

#endif /* CAM_BOOT_STAGE_H */
