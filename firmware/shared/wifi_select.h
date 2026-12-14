/**
 * @file wifi_select.h
 * @brief Chon Wi-Fi STA trong danh sach nhieu AP: thu AP da nho (NVS) truoc,
 *        roi den AP con lai, cuoi cung roi ve SoftAP du phong.
 *
 * Module nay CO TINH khong phu thuoc ESP-IDF: toan bo logic chon mang la ham
 * thuan (pure) de chay duoc unit test tren host (gcc) qua `pnpm test:firmware`,
 * va de hai firmware `esp32-cam` / `esp32-s3-gateway` dung CHUNG mot luat.
 *
 * VI SAO PHAI TACH: ban dau moi firmware tu viet vong lap "thu AP, neu that bai
 * thi bat SoftAP". Hai ban sao do troi lech nhau (mot ben so sanh SSID theo
 * `strcmp`, ben kia theo do dai), va khong the test duoc tren may khong co
 * board. Gom ve mot state machine nghia la: mot cho de sua, va 30+ assertion
 * host chay trong <1 s moi lan `pnpm test:firmware`.
 *
 * LUU Y VE SSID 1 KY TU: mot trong hai mang uu tien co SSID la "." (dung MOT
 * ky tu dau cham). Moi cho trong module nay so sanh do dai bang `>= 1` chu
 * khong phai `> 1`, va khong bao gio dung SSID lam khoa NVS — chi so thu tu
 * `last_idx` moi duoc ghi.
 */
#ifndef WIFI_SELECT_H
#define WIFI_SELECT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** So mang uu tien (slot 0, slot 1). */
#define WIFI_SELECT_MAX_AP 2
/** 32 byte SSID toi da theo chuan Wi-Fi + NUL. */
#define WIFI_SELECT_SSID_MAX 33
/** 64 byte password toi da theo chuan Wi-Fi + NUL. */
#define WIFI_SELECT_PASS_MAX 65
/** Thoi gian cho mot lan thu STA (10-12 s theo yeu cau van hanh). */
#define WIFI_SELECT_STA_TIMEOUT_MS 11000
/** Ten namespace NVS luu `last_idx`. */
#define WIFI_SELECT_NVS_NAMESPACE "wifi_pref"
/** Khoa `last_idx` trong namespace tren. */
#define WIFI_SELECT_NVS_KEY "last_idx"

/** Mot mang: SSID + password. SSID rong nghia la slot khong dung. */
typedef struct {
    char ssid[WIFI_SELECT_SSID_MAX];
    char pass[WIFI_SELECT_PASS_MAX];
} wifi_select_ap_t;

/** Danh sach mang da loc (chi chua slot hop le, giu nguyen thu tu uu tien). */
typedef struct {
    wifi_select_ap_t ap[WIFI_SELECT_MAX_AP];
    int count;
} wifi_select_list_t;

typedef enum {
    WIFI_SELECT_IDLE = 0,    /**< Chua goi init. */
    WIFI_SELECT_TRYING,      /**< Dang thu `order[attempt]`. */
    WIFI_SELECT_STA_OK,      /**< Da vao duoc LAN; `success_idx` la slot. */
    WIFI_SELECT_AP_FALLBACK, /**< Het luot: bat SoftAP du phong. */
} wifi_select_state_t;

/** Trang thai chay cua state machine. */
typedef struct {
    wifi_select_list_t list;
    int last_idx;    /**< Slot doc tu NVS luc boot (da clamp). */
    int attempt;     /**< Chi so trong `order`. */
    int order[WIFI_SELECT_MAX_AP];
    int success_idx; /**< -1 khi chua vao duoc mang nao. */
    wifi_select_state_t state;
} wifi_select_ctx_t;

/* ---- Ham thuan (pure), test truc tiep tren host ------------------------ */

/**
 * SSID hop le: dai 1..32 ky tu, khong chua byte NUL.
 * "." (mot ky tu) LA HOP LE — day la ca dung cua mang thu 2.
 */
bool wifi_select_ssid_valid(const char *ssid);

/** Password hop le: dai 0..64 (rong = mang mo). */
bool wifi_select_pass_valid(const char *pass);

/** Copy mot cap vao list. Tra false neu SSID khong hop le (slot bi bo qua). */
bool wifi_select_add(wifi_select_list_t *list, const char *ssid, const char *pass);

/**
 * Dung list tu hai cap (ssid0/pass0, ssid1/pass1). Slot nao SSID khong hop le
 * hoac rong thi bi bo qua va cac slot sau don len — nho vay `count` luon bang
 * so mang that su dung duoc.
 *
 * @return so mang hop le (0..WIFI_SELECT_MAX_AP).
 */
int wifi_select_build(wifi_select_list_t *list, const char *ssid0, const char *pass0,
                      const char *ssid1, const char *pass1);

/**
 * Ep `last_idx` (doc tu NVS) vao mien [0, count).
 * Gia tri rac/am/qua lon deu dua ve 0 — khong bao gio de state machine doc
 * ngoai mang.
 */
int wifi_select_clamp_idx(int last_idx, int count);

/**
 * Thu tu thu: `last_idx` truoc, cac slot con lai theo thu tu tang dan.
 *
 * @param order_out mang it nhat `count` phan tu.
 * @return so phan tu da ghi.
 */
int wifi_select_order(int last_idx, int count, int *order_out);

/**
 * Co can ghi NVS khong: CHI khi mang vua vao duoc khac mang da nho.
 * Day la rang buoc "tranh ghi mon Flash vo ich" — boot lai vao dung mang cu
 * thi khong duoc ghi gi ca.
 */
bool wifi_select_should_persist(int last_idx, int success_idx);

/* ---- State machine ----------------------------------------------------- */

/** Khoi tao cho danh sach + `last_idx` doc tu NVS. */
void wifi_select_init(wifi_select_ctx_t *ctx, const wifi_select_list_t *list, int last_idx);

/** Slot can thu ngay bay gio, -1 khi da ket thuc (STA_OK hoac AP_FALLBACK). */
int wifi_select_current_idx(const wifi_select_ctx_t *ctx);

/** Driver bao da co IP: chot `success_idx`, sang STA_OK. */
void wifi_select_on_success(wifi_select_ctx_t *ctx);

/** Driver bao het thoi gian cho slot hien tai: sang slot ke, hoac AP_FALLBACK. */
void wifi_select_on_failure(wifi_select_ctx_t *ctx);

/** True neu phai ghi `last_idx` xuong NVS (xem `wifi_select_should_persist`). */
bool wifi_select_need_persist(const wifi_select_ctx_t *ctx);

/** Ten trang thai de in log (khong bao gio NULL). */
const char *wifi_select_state_name(wifi_select_state_t state);

#ifdef __cplusplus
}
#endif

#endif /* WIFI_SELECT_H */
