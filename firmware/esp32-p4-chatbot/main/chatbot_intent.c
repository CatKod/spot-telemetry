/**
 * @file chatbot_intent.c
 * @brief Hieu cau hoi tieng Viet bang luat — portable C.
 *
 * Chuan hoa: bo dau tieng Viet (decode UTF-8 -> codepoint -> ASCII co so),
 * viet thuong, gop khoang trang. Nho vay "Còn mấy chỗ trống?" va
 * "con may cho trong" deu khop cung mot tap tu khoa, va nguoi dung go khong
 * dau tren ban phim dien thoai van dung.
 */

#include "chatbot_intent.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* ---- Giai ma UTF-8 ------------------------------------------------------
 *
 * Chi can dung cho tieng Viet: 1, 2 hoac 3 byte. Byte loi -> tra U+FFFD de
 * khong lam treo vong lap.
 */
typedef uint32_t cp_t;

static cp_t utf8_next(const unsigned char **cursor) {
    const unsigned char *p = *cursor;
    cp_t cp;
    int extra;

    if (p[0] < 0x80) {
        cp = p[0];
        extra = 0;
    } else if ((p[0] & 0xE0) == 0xC0) {
        cp = (cp_t)(p[0] & 0x1F);
        extra = 1;
    } else if ((p[0] & 0xF0) == 0xE0) {
        cp = (cp_t)(p[0] & 0x0F);
        extra = 2;
    } else if ((p[0] & 0xF8) == 0xF0) {
        cp = (cp_t)(p[0] & 0x07);
        extra = 3;
    } else {
        *cursor = p + 1;
        return 0xFFFD;
    }

    for (int i = 1; i <= extra; i++) {
        if ((p[i] & 0xC0) != 0x80) {
            *cursor = p + i;
            return 0xFFFD;
        }
        cp = (cp << 6) | (cp_t)(p[i] & 0x3F);
    }
    *cursor = p + extra + 1;
    return cp;
}

/**
 * Codepoint tieng Viet -> chu ASCII co so (chu thuong).
 * Tra 0 nghia la "khong phai chu tieng Viet".
 */
static char cp_to_ascii(cp_t cp) {
    /* Latin-1 Supplement: nguyen am co dau + d/D. */
    switch (cp) {
        case 0x00C0: case 0x00C1: case 0x00C2: case 0x00C3: case 0x00E0:
        case 0x00E1: case 0x00E2: case 0x00E3:
            return 'a';
        case 0x00C8: case 0x00C9: case 0x00CA: case 0x00E8: case 0x00E9:
        case 0x00EA:
            return 'e';
        case 0x00CC: case 0x00CD: case 0x00EC: case 0x00ED:
            return 'i';
        case 0x00D2: case 0x00D3: case 0x00D4: case 0x00D5: case 0x00F2:
        case 0x00F3: case 0x00F4: case 0x00F5:
            return 'o';
        case 0x00D9: case 0x00DA: case 0x00F9: case 0x00FA:
            return 'u';
        case 0x00DD: case 0x00FD:
            return 'y';
        /* Latin Extended-A: a breve, d bar, o horn, u horn. */
        case 0x0102: case 0x0103:
            return 'a';
        case 0x0110: case 0x0111:
            return 'd';
        case 0x01A0: case 0x01A1:
            return 'o';
        case 0x01AF: case 0x01B0:
            return 'u';
        default:
            break;
    }

    /* Latin Extended Additional: khoi tieng Viet lien tuc. */
    if (cp >= 0x1EA0 && cp <= 0x1EB7) {
        return 'a'; /* A + thanh (23 ky tu) */
    }
    if (cp >= 0x1EB8 && cp <= 0x1EC7) {
        return 'e'; /* E + thanh (16) */
    }
    if (cp >= 0x1EC8 && cp <= 0x1ECB) {
        return 'i'; /* I + thanh (4) */
    }
    if (cp >= 0x1ECC && cp <= 0x1EE3) {
        return 'o'; /* O, O horn (24) */
    }
    if (cp >= 0x1EE4 && cp <= 0x1EF1) {
        return 'u'; /* U, U horn (14) */
    }
    if (cp >= 0x1EF2 && cp <= 0x1EF9) {
        return 'y'; /* Y + thanh (8) */
    }
    return 0;
}

bool chat_normalize(const char *in, char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return false;
    }
    out[0] = '\0';
    if (in == NULL) {
        return true;
    }

    const unsigned char *p = (const unsigned char *)in;
    size_t i = 0;
    bool last_space = true; /* cat khoang trang dau */

    while (*p != '\0') {
        cp_t cp = utf8_next(&p);
        if (cp == 0xFFFD) {
            continue;
        }

        char ascii;
        if (cp < 0x80) {
            ascii = (char)cp;
        } else {
            ascii = cp_to_ascii(cp);
        }
        if (ascii == 0) {
            /* Ngoai bang chu tieng Viet (emoji, CJK...): bo qua. */
            continue;
        }

        char c = (char)tolower((unsigned char)ascii);
        if (c == ' ' || c == '\t' || c == '\n' || c == '\r') {
            if (!last_space) {
                if (i + 1 >= out_len) {
                    out[i] = '\0';
                    return false;
                }
                out[i++] = ' ';
                last_space = true;
            }
            continue;
        }
        /*
         * Chi giu chu va so: dau cau va dau gach khong co y nghia voi viec
         * khop tu khoa, va "51A-123.45" phai thanh "51a12345" de trich duoc
         * bien so (contract quy dinh bien so da bo dau cach).
         */
        if (!isalnum((unsigned char)c)) {
            continue;
        }
        if (i + 1 >= out_len) {
            out[i] = '\0';
            return false;
        }
        out[i++] = c;
        last_space = false;
    }

    /* Bo khoang trang cuoi. */
    while (i > 0 && out[i - 1] == ' ') {
        i--;
    }
    out[i] = '\0';
    return true;
}

/* ---- Trich xuat tham so ------------------------------------------------- */

/** Bien so: 2 so + 1-2 chu + 4-5 so, hoac 4 so + 3-4 chu (bien cu). */
static void extract_plate(const char *norm, char *out, size_t out_len) {
    out[0] = '\0';
    size_t len = strlen(norm);

    /* Dang moi: 51A12345 / 51A-123.45 da bi chuan hoa bo dau gach. */
    for (size_t i = 0; i + 7 <= len; i++) {
        if (i > 0 && isalnum((unsigned char)norm[i - 1])) {
            continue;
        }
        if (!isdigit((unsigned char)norm[i]) || !isdigit((unsigned char)norm[i + 1])) {
            continue;
        }
        size_t j = i + 2;
        if (!isalpha((unsigned char)norm[j])) {
            continue;
        }
        j++;
        /* Cho phep 2 chu cai (vd 51LD). */
        size_t letters = 1;
        while (letters < 2 && isalpha((unsigned char)norm[j])) {
            j++;
            letters++;
        }
        size_t digits = 0;
        size_t digit_start = j;
        while (isdigit((unsigned char)norm[j])) {
            j++;
            digits++;
        }
        if (digits < 4 || digits > 5) {
            continue;
        }
        size_t total = j - i;
        if (total + 1 > out_len) {
            return;
        }
        for (size_t k = 0; k < total; k++) {
            out[k] = (char)toupper((unsigned char)norm[i + k]);
        }
        out[total] = '\0';
        (void)digit_start;
        return;
    }

    /* Dang cu: 4 so + 2-3 chu (vd 1234AB / 1234ABC). */
    for (size_t i = 0; i + 6 <= len; i++) {
        if (i > 0 && isalnum((unsigned char)norm[i - 1])) {
            continue;
        }
        size_t j = i;
        size_t digits = 0;
        while (isdigit((unsigned char)norm[j]) && digits < 4) {
            j++;
            digits++;
        }
        if (digits != 4) {
            continue;
        }
        size_t letters = 0;
        while (isalpha((unsigned char)norm[j]) && letters < 3) {
            j++;
            letters++;
        }
        if (letters < 2) {
            continue;
        }
        /* Khong duoc dinh them chu/so ngay sau (tranh cat giua mot tu dai). */
        if (isalnum((unsigned char)norm[j])) {
            continue;
        }
        size_t total = j - i;
        if (total + 1 > out_len) {
            return;
        }
        for (size_t k = 0; k < total; k++) {
            out[k] = (char)toupper((unsigned char)norm[i + k]);
        }
        out[total] = '\0';
        return;
    }
}

/**
 * Ma the: 8-16 ky tu hex, hoac duoi dang "the 1234" (so 4-16 chu so).
 * Bo qua bien so da trich de khong nham 51A12345 thanh ma the.
 */
static void extract_card(const char *norm, const char *plate, char *out, size_t out_len) {
    out[0] = '\0';

    const char *keys[] = {"the ", "ma the ", "card "};
    const char *start = NULL;
    for (size_t k = 0; k < sizeof(keys) / sizeof(keys[0]); k++) {
        const char *at = strstr(norm, keys[k]);
        if (at != NULL) {
            start = at + strlen(keys[k]);
            break;
        }
    }
    if (start == NULL) {
        return;
    }
    while (*start == ' ') {
        start++;
    }

    size_t n = 0;
    while (isalnum((unsigned char)start[n]) && n + 1 < out_len) {
        n++;
    }
    if (n < 4) {
        return;
    }
    if (plate[0] != '\0') {
        char candidate[CHAT_MAX_CARD];
        size_t c = 0;
        for (size_t i = 0; i < n && c + 1 < sizeof(candidate); i++) {
            candidate[c++] = (char)toupper((unsigned char)start[i]);
        }
        candidate[c] = '\0';
        if (strcmp(candidate, plate) == 0) {
            return; /* day la bien so, khong phai ma the */
        }
        if (c + 1 > out_len) {
            return;
        }
        (void)snprintf(out, out_len, "%s", candidate);
        return;
    }
    for (size_t i = 0; i < n && i + 1 < out_len; i++) {
        out[i] = (char)toupper((unsigned char)start[i]);
    }
    out[n] = '\0';
}

/* ---- Nhan dien y dinh --------------------------------------------------- */

static bool has(const char *hay, const char *needle) { return strstr(hay, needle) != NULL; }

void chat_parse_query(const char *text, chat_query_t *out) {
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->intent = CHAT_INTENT_UNKNOWN;

    char norm[CHAT_MAX_TEXT];
    if (!chat_normalize(text, norm, sizeof(norm)) || norm[0] == '\0') {
        return;
    }

    extract_plate(norm, out->plate, sizeof(out->plate));
    extract_card(norm, out->plate, out->card, sizeof(out->card));

    /*
     * Thu tu quan trong: intent cu the truoc, chung sau. "mo cong" phai duoc
     * nhan ra TRUOC "cong" (gate status), neu khong cau "mo cong giup toi" se
     * bi hieu la hoi trang thai cong.
     */
    if (has(norm, "mo cong") || has(norm, "mo cua") || has(norm, "open gate") ||
        has(norm, "mo barie") || has(norm, "mo thanh chan")) {
        out->intent = CHAT_INTENT_OPEN_GATE;
        return;
    }
    if (has(norm, "phi") || has(norm, "gia") || has(norm, "bao nhieu tien") ||
        has(norm, "tien gui")) {
        out->intent = CHAT_INTENT_FEE;
        return;
    }
    if (out->plate[0] != '\0' &&
        (has(norm, "xe cua toi") || has(norm, "tim xe") || has(norm, "xe toi") ||
         has(norm, "o nao") || has(norm, "dau roi") || has(norm, "gui o dau") ||
         has(norm, "xe dau"))) {
        out->intent = CHAT_INTENT_FIND_CAR;
        return;
    }
    if (out->card[0] != '\0' &&
        (has(norm, "the") || has(norm, "con han") || has(norm, "het han"))) {
        out->intent = CHAT_INTENT_CHECK_CARD;
        return;
    }
    if (has(norm, "con may") || has(norm, "bao nhieu cho") || has(norm, "cho trong") ||
        has(norm, "con trong") || has(norm, "còn trong") || has(norm, "o trong")) {
        out->intent = CHAT_INTENT_FREE_SLOTS;
        return;
    }
    if (has(norm, "o nao") || has(norm, "so do") || has(norm, "danh sach o") ||
        has(norm, "o trong o dau") || has(norm, "o nao trong")) {
        out->intent = CHAT_INTENT_SLOT_MAP;
        return;
    }
    if (has(norm, "cong") || has(norm, "barie") || has(norm, "thanh chan")) {
        out->intent = CHAT_INTENT_GATE_STATUS;
        return;
    }
    if (has(norm, "chao") || has(norm, "hello") || has(norm, "hi ") || has(norm, "alo")) {
        out->intent = CHAT_INTENT_GREETING;
        return;
    }
    if (has(norm, "tam biet") || has(norm, "bye") || has(norm, "cam on")) {
        out->intent = CHAT_INTENT_GOODBYE;
        return;
    }
    if (has(norm, "giup") || has(norm, "lam duoc gi") || has(norm, "huong dan")) {
        out->intent = CHAT_INTENT_HELP;
        return;
    }
}

const char *chat_intent_name(chat_intent_t intent) {
    switch (intent) {
        case CHAT_INTENT_GREETING:
            return "GREETING";
        case CHAT_INTENT_FREE_SLOTS:
            return "FREE_SLOTS";
        case CHAT_INTENT_SLOT_MAP:
            return "SLOT_MAP";
        case CHAT_INTENT_FIND_CAR:
            return "FIND_CAR";
        case CHAT_INTENT_CHECK_CARD:
            return "CHECK_CARD";
        case CHAT_INTENT_FEE:
            return "FEE";
        case CHAT_INTENT_GATE_STATUS:
            return "GATE_STATUS";
        case CHAT_INTENT_OPEN_GATE:
            return "OPEN_GATE";
        case CHAT_INTENT_HELP:
            return "HELP";
        case CHAT_INTENT_GOODBYE:
            return "GOODBYE";
        default:
            return "UNKNOWN";
    }
}
