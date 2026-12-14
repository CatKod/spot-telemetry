/**
 * @file wifi_select.c
 * @brief Cai dat state machine chon Wi-Fi. Khong include bat ky header ESP-IDF
 *        nao — chi <string.h> — de bien dich duoc bang gcc tren host.
 */

#include "wifi_select.h"

#include <string.h>

bool wifi_select_ssid_valid(const char *ssid) {
    if (ssid == NULL) {
        return false;
    }
    const size_t len = strlen(ssid);
    /*
     * >= 1 chu khong phai > 1: mang thu 2 co SSID la "." (mot dau cham). Moi
     * kiem tra kieu "strlen > 1" deu loai nham no, va do la ca dung duoc ghi
     * trong yeu cau van hanh.
     */
    return len >= 1 && len <= 32;
}

bool wifi_select_pass_valid(const char *pass) {
    if (pass == NULL) {
        return true; /* NULL = mang mo */
    }
    return strlen(pass) <= 64;
}

bool wifi_select_add(wifi_select_list_t *list, const char *ssid, const char *pass) {
    if (list == NULL || list->count >= WIFI_SELECT_MAX_AP) {
        return false;
    }
    if (!wifi_select_ssid_valid(ssid) || !wifi_select_pass_valid(pass)) {
        return false;
    }
    wifi_select_ap_t *dst = &list->ap[list->count];
    (void)memset(dst, 0, sizeof(*dst));
    /* `strncpy` + ep NUL: SSID 32 ky tu van con cho NUL. */
    (void)strncpy(dst->ssid, ssid, WIFI_SELECT_SSID_MAX - 1);
    dst->ssid[WIFI_SELECT_SSID_MAX - 1] = '\0';
    if (pass != NULL) {
        (void)strncpy(dst->pass, pass, WIFI_SELECT_PASS_MAX - 1);
        dst->pass[WIFI_SELECT_PASS_MAX - 1] = '\0';
    }
    list->count++;
    return true;
}

int wifi_select_build(wifi_select_list_t *list, const char *ssid0, const char *pass0,
                      const char *ssid1, const char *pass1) {
    if (list == NULL) {
        return 0;
    }
    (void)memset(list, 0, sizeof(*list));
    (void)wifi_select_add(list, ssid0, pass0);
    (void)wifi_select_add(list, ssid1, pass1);
    return list->count;
}

int wifi_select_clamp_idx(int last_idx, int count) {
    if (count <= 0) {
        return 0;
    }
    if (last_idx < 0 || last_idx >= count) {
        /*
         * Gia tri rac (Flash moi = 0xFF..., hoac NVS tu firmware khac) dua ve
         * slot 0. Khong bao gio de state machine doc ngoai mang.
         */
        return 0;
    }
    return last_idx;
}

int wifi_select_order(int last_idx, int count, int *order_out) {
    if (order_out == NULL || count <= 0) {
        return 0;
    }
    const int start = wifi_select_clamp_idx(last_idx, count);
    int n = 0;
    /* Slot da nho di truoc. */
    order_out[n++] = start;
    /* Cac slot con lai theo thu tu tang dan (uu tien slot 0 la mang chinh). */
    for (int i = 0; i < count; i++) {
        if (i != start) {
            order_out[n++] = i;
        }
    }
    return n;
}

bool wifi_select_should_persist(int last_idx, int success_idx) {
    /*
     * Chi ghi khi khac. Boot lai vao dung mang cu ~99% thoi gian, nen neu so
     * sanh sai cho nay thi Flash bi ghi moi lan boot — dung thu ma yeu cau
     * "tranh ghi mon" cam.
     */
    return success_idx >= 0 && success_idx != last_idx;
}

void wifi_select_init(wifi_select_ctx_t *ctx, const wifi_select_list_t *list, int last_idx) {
    if (ctx == NULL) {
        return;
    }
    (void)memset(ctx, 0, sizeof(*ctx));
    ctx->success_idx = -1;
    ctx->attempt = 0;
    if (list != NULL) {
        ctx->list = *list;
    }
    ctx->last_idx = wifi_select_clamp_idx(last_idx, ctx->list.count);
    const int n = wifi_select_order(ctx->last_idx, ctx->list.count, ctx->order);
    if (n <= 0) {
        /* Khong co mang nao hop le -> di thang vao SoftAP. */
        ctx->state = WIFI_SELECT_AP_FALLBACK;
        return;
    }
    ctx->state = WIFI_SELECT_TRYING;
}

int wifi_select_current_idx(const wifi_select_ctx_t *ctx) {
    if (ctx == NULL || ctx->state != WIFI_SELECT_TRYING) {
        return -1;
    }
    if (ctx->attempt < 0 || ctx->attempt >= ctx->list.count) {
        return -1;
    }
    return ctx->order[ctx->attempt];
}

void wifi_select_on_success(wifi_select_ctx_t *ctx) {
    if (ctx == NULL) {
        return;
    }
    const int idx = wifi_select_current_idx(ctx);
    if (idx < 0) {
        return;
    }
    ctx->success_idx = idx;
    ctx->state = WIFI_SELECT_STA_OK;
}

void wifi_select_on_failure(wifi_select_ctx_t *ctx) {
    if (ctx == NULL || ctx->state != WIFI_SELECT_TRYING) {
        return;
    }
    ctx->attempt++;
    if (ctx->attempt >= ctx->list.count) {
        ctx->state = WIFI_SELECT_AP_FALLBACK;
        return;
    }
    ctx->state = WIFI_SELECT_TRYING;
}

bool wifi_select_need_persist(const wifi_select_ctx_t *ctx) {
    if (ctx == NULL || ctx->state != WIFI_SELECT_STA_OK) {
        return false;
    }
    return wifi_select_should_persist(ctx->last_idx, ctx->success_idx);
}

const char *wifi_select_state_name(wifi_select_state_t state) {
    switch (state) {
        case WIFI_SELECT_IDLE:
            return "idle";
        case WIFI_SELECT_TRYING:
            return "trying";
        case WIFI_SELECT_STA_OK:
            return "sta_ok";
        case WIFI_SELECT_AP_FALLBACK:
            return "ap_fallback";
        default:
            break;
    }
    return "unknown";
}
