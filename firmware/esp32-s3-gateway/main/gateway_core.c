/**
 * @file gateway_core.c
 * @brief Logic quyet dinh mo/deny cong cua ESP32-S3 — portable C.
 */

#include "gateway_core.h"

#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* --------------------------------------------------------------------- */
/* Chuan hoa bien so                                                     */
/* --------------------------------------------------------------------- */

bool gw_normalize_plate(const char *in, char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return false;
    }
    out[0] = '\0';
    if (in == NULL) {
        return false;
    }

    size_t i = 0;
    for (const char *p = in; *p != '\0'; p++) {
        unsigned char c = (unsigned char)*p;
        /* Giu chi ky tu chuoi: bo khoang trang, dau cach, dau '-', '.', '_'
         * va moi ky tu khong phai alphanumeric. */
        if (!isalnum(c)) {
            continue;
        }
        if (i + 1 >= out_len) {
            out[i] = '\0';
            return false; /* qua dai -> khong hop le */
        }
        out[i++] = (char)toupper(c);
    }
    out[i] = '\0';
    return (i > 0);
}

/* --------------------------------------------------------------------- */
/* Levenshtein                                                            */
/* --------------------------------------------------------------------- */

int gw_levenshtein(const char *a, const char *b) {
    if (a == NULL || b == NULL) {
        return 0;
    }
    size_t la = strlen(a);
    size_t lb = strlen(b);
    if (la == 0) {
        return (int)lb;
    }
    if (lb == 0) {
        return (int)la;
    }

    /* Hai hang: cho do nho nhat, tranh cap phat O(n*m) bo nho. */
    size_t width = lb + 1;
    int *prev = (int *)malloc(width * sizeof(int));
    int *curr = (int *)malloc(width * sizeof(int));
    if (prev == NULL || curr == NULL) {
        free(prev);
        free(curr);
        return (la > lb) ? (int)la : (int)lb;
    }

    for (size_t j = 0; j <= lb; j++) {
        prev[j] = (int)j;
    }

    for (size_t i = 1; i <= la; i++) {
        curr[0] = (int)i;
        for (size_t j = 1; j <= lb; j++) {
            int cost = (a[i - 1] == b[j - 1]) ? 0 : 1;
            int del = prev[j] + 1;
            int ins = curr[j - 1] + 1;
            int sub = prev[j - 1] + cost;
            int best = del < ins ? del : ins;
            if (sub < best) {
                best = sub;
            }
            curr[j] = best;
        }
        int *tmp = prev;
        prev = curr;
        curr = tmp;
    }

    int result = prev[lb];
    free(prev);
    free(curr);
    return result;
}

bool gw_plate_fuzzy_match(const char *a, const char *b, int max_distance) {
    if (a == NULL || b == NULL) {
        return false;
    }
    char na[GW_MAX_PLATE];
    char nb[GW_MAX_PLATE];
    if (!gw_normalize_plate(a, na, sizeof(na)) || !gw_normalize_plate(b, nb, sizeof(nb))) {
        return false;
    }
    if (strcmp(na, nb) == 0) {
        return true;
    }
    return gw_levenshtein(na, nb) <= max_distance;
}

/* --------------------------------------------------------------------- */
/* Quyet dinh                                                             */
/* --------------------------------------------------------------------- */

/** The Master, theo `contracts/uart-protocol/README.md` muc 4.3. */
#define GW_MASTER_UID "MASTER001"

bool gw_is_master_uid(const char *uid) {
    size_t i;

    if (uid == NULL) {
        return false;
    }
    /* So sanh khong phan biet hoa thuong, va bo qua ky tu khong phai chu/so
     * (dau '-' hoac khoang trang do terminal chen vao). */
    {
        char norm[16];
        size_t n = 0;

        for (i = 0; uid[i] != '\0' && n + 1 < sizeof(norm); i++) {
            char c = uid[i];

            if (c >= 'a' && c <= 'z') {
                c = (char)(c - 'a' + 'A');
            }
            if ((c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9')) {
                norm[n++] = c;
            }
        }
        norm[n] = '\0';
        return strcmp(norm, GW_MASTER_UID) == 0;
    }
}

static void decision_reset(gw_decision_t *out) {
    memset(out, 0, sizeof(*out));
    out->gate = GW_GATE_CLOSED;
    out->action = GW_ACTION_DENIED_MISMATCH;
    strcpy(out->tft_color, "WHITE");
    out->hold_ms = 0;
}

static void decision_open(gw_decision_t *out, gw_action_t action, const char *msg,
                          const char *color, long hold_ms) {
    out->open = true;
    out->action = action;
    out->gate = GW_GATE_OPEN;
    out->needs_review = false;
    snprintf(out->tft_msg, sizeof(out->tft_msg), "%s", (msg != NULL) ? msg : "");
    snprintf(out->tft_color, sizeof(out->tft_color), "%s", (color != NULL) ? color : "GREEN");
    out->hold_ms = hold_ms;
}

void gw_decide(gw_direction_t dir, const gw_context_t *ctx, gw_decision_t *out) {
    if (out == NULL) {
        return;
    }
    decision_reset(out);
    if (ctx == NULL) {
        snprintf(out->tft_msg, sizeof(out->tft_msg), "LOI HE THONG");
        snprintf(out->tft_color, sizeof(out->tft_color), "RED");
        out->needs_review = true;
        return;
    }

    /*
     * Chuan hoa bien so OCR TRUOC moi nhanh return.
     *
     * Truoc day khoi nay nam sau cac nhanh admin/master/vo-hieu, nen ba nhanh do
     * khong bao gio mang bien so xuong TFT — quet the Master de mo khan cap thi
     * man hinh khong hien bien so du CAM da doc duoc. Dat o day thi moi nhanh
     * return deu da co `out->plate`.
     *
     * Chuoi rong la hop le: no nghia "lan nay khong co ket qua OCR", va H7 hien
     * dong mac dinh thay vi bien so cu.
     */
    char ocr[GW_MAX_PLATE];
    if (!gw_normalize_plate(ctx->ocr_plate, ocr, sizeof(ocr))) {
        ocr[0] = '\0';
    }
    snprintf(out->plate, sizeof(out->plate), "%s", ocr);

    /* 1. Admin override -> luon mo. */
    if (ctx->admin_override) {
        decision_open(out, GW_ACTION_OPENED_ADMIN, "ADMIN OVERRIDE", "BLUE", 8000);
        return;
    }

    /* 2. The Master -> luon mo, ke ca khi bai day. */
    if (ctx->card_is_master) {
        decision_open(out, GW_ACTION_OPENED_ADMIN, "MASTER CARD - EMERGENCY", "BLUE", 10000);
        return;
    }

    /* 3. The bi vo hieu hoa -> tu choi. */
    if (ctx->card_known && !ctx->card_is_active) {
        snprintf(out->tft_msg, sizeof(out->tft_msg), "THE DA VO HIEU HOA");
        snprintf(out->tft_color, sizeof(out->tft_color), "RED");
        out->action = GW_ACTION_DENIED_MISMATCH;
        out->needs_review = true;
        return;
    }

    /* 4. The khong ton tai trong DB -> tu choi, admin xu ly sau. */
    if (!ctx->card_known) {
        snprintf(out->tft_msg, sizeof(out->tft_msg), "THE KHONG HOP LE");
        snprintf(out->tft_color, sizeof(out->tft_color), "RED");
        out->action = GW_ACTION_DENIED_MISMATCH;
        out->needs_review = true;
        return;
    }

    if (dir == GW_DIR_IN) {
        /* 5. Bai day -> khong mo cho xe vao. */
        if (ctx->free_slots <= 0) {
            snprintf(out->tft_msg, sizeof(out->tft_msg), "BAI DA DAY");
            snprintf(out->tft_color, sizeof(out->tft_color), "RED");
            out->action = GW_ACTION_DENIED_FULL;
            out->gate = GW_GATE_CLOSED;
            out->needs_review = false;
            return;
        }

        /* 6. Co OCR -> mo. Do tin cay thap -> van mo nhung can review. */
        if (ocr[0] != '\0') {
            decision_open(out, GW_ACTION_OPENED_AUTO, "XIN CHAO - CHAO BAN", "GREEN", 5000);
            if (ctx->ocr_confidence < 0.6f) {
                out->needs_review = true;
                snprintf(out->tft_color, sizeof(out->tft_color), "YELLOW");
            }
            return;
        }

        /* 7. Khong co OCR -> fallback RFID. Van mo, nhung UNVERIFIED. */
        decision_open(out, GW_ACTION_OPENED_AUTO, "RFID ONLY - UNVERIFIED", "YELLOW", 5000);
        out->needs_review = true;
        return;
    }

    /* --- Chuyen OUT --- */

    /* 8. Khong co bien so luu -> chi fallback RFID. */
    if (ctx->session_plate[0] == '\0') {
        decision_open(out, GW_ACTION_OPENED_AUTO, "RA XE - RFID ONLY", "YELLOW", 5000);
        out->needs_review = true;
        return;
    }

    /* 9. Khong doc duoc bien so -> fallback RFID. */
    if (ocr[0] == '\0') {
        decision_open(out, GW_ACTION_OPENED_AUTO, "RA XE - RFID ONLY", "YELLOW", 5000);
        out->needs_review = true;
        return;
    }

    /* 10. So sanh bien so: khop -> mo; lech > 1 ky tu -> can admin. */
    if (gw_plate_fuzzy_match(ctx->session_plate, ocr, 1)) {
        decision_open(out, GW_ACTION_OPENED_AUTO, "CAM ON - HEN GAP LAI", "GREEN", 5000);
        return;
    }

    snprintf(out->tft_msg, sizeof(out->tft_msg), "LECH BIEN SO - CAN ADMIN");
    snprintf(out->tft_color, sizeof(out->tft_color), "YELLOW");
    out->open = false;
    out->gate = GW_GATE_CLOSED;
    out->action = GW_ACTION_DENIED_MISMATCH;
    out->needs_review = true;
}

/* --------------------------------------------------------------------- */
/* Serialize lenh servo                                                   */
/* --------------------------------------------------------------------- */

size_t gw_build_cmd(const gw_decision_t *decision, char *out, size_t out_len, const char *cmd_id) {
    if (out == NULL || decision == NULL || out_len == 0) {
        return 0;
    }
    const char *servo = decision->open ? "OPEN" : "CLOSE";

    int n = snprintf(out, out_len,
                     "{\"type\":\"cmd\",\"servo\":\"%s\",\"tft_msg\":\"%s\",\"tft_color\":\"%s\"",
                     servo, decision->tft_msg, decision->tft_color);
    if (n < 0 || (size_t)n >= out_len) {
        return 0;
    }
    size_t len = (size_t)n;

    if (decision->hold_ms > 0) {
        int m = snprintf(out + len, out_len - len, ",\"hold_ms\":%ld", decision->hold_ms);
        if (m < 0 || (size_t)m >= out_len - len) {
            return 0;
        }
        len += (size_t)m;
    }
    /*
     * Bien so OCR — truong RIENG, khong nhoi vao `tft_msg`.
     *
     * `tft_msg` mang thong bao nghiep vu ("XIN CHAO - CHAO BAN"); bien so la du
     * lieu doc duoc tu CAM. Nhoi chung (commit c964fd5) lam H7 ghi de dong goi
     * y va dong the RFID, nen nguoi dung khong con thay quet the nao.
     *
     * Chi phat khi co bien so: khung khong co truong nay van hop le theo schema
     * (khong nam trong `required`), va H7 phan biet duoc "lan nay khong co OCR"
     * voi "OCR doc ra chuoi rong".
     */
    if (decision->plate[0] != '\0') {
        int m = snprintf(out + len, out_len - len, ",\"plate\":\"%s\"", decision->plate);
        if (m < 0 || (size_t)m >= out_len - len) {
            return 0;
        }
        len += (size_t)m;
    }
    if (cmd_id != NULL && cmd_id[0] != '\0') {
        int m = snprintf(out + len, out_len - len, ",\"cmd_id\":\"%s\"}", cmd_id);
        if (m < 0 || (size_t)m >= out_len - len) {
            return 0;
        }
        len += (size_t)m;
    } else {
        int m = snprintf(out + len, out_len - len, "}");
        if (m < 0 || (size_t)m >= out_len - len) {
            return 0;
        }
        len += (size_t)m;
    }
    return len;
}
