/**
 * @file chatbot_reply.c
 * @brief Template cau tra loi tieng Viet — portable C.
 *
 * Nguyên tac: chi noi dieu du lieu cho phep. Khong co du lieu -> noi ro la
 * "chua co du lieu", khong doan.
 */

#include "chatbot_reply.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define ARRAY_LEN(a) (sizeof(a) / sizeof((a)[0]))

/** Ghep danh sach o co xe thanh "1, 2, 3". */
static void join_occupied(const p4_context_t *ctx, char *out, size_t out_len) {
    out[0] = '\0';
    if (ctx == NULL || ctx->occupied_count <= 0) {
        return;
    }
    size_t w = 0;
    for (int i = 0; i < ctx->occupied_count; i++) {
        int n = snprintf(out + w, out_len - w, "%s%u", (i == 0) ? "" : ", ",
                         (unsigned)ctx->occupied[i]);
        if (n < 0 || (size_t)n >= out_len - w) {
            return;
        }
        w += (size_t)n;
    }
}

/** Ghep danh sach o con trong thanh "1, 2, 3". */
static void join_free(const p4_context_t *ctx, char *out, size_t out_len) {
    out[0] = '\0';
    if (ctx == NULL) {
        return;
    }
    size_t w = 0;
    bool first = true;
    for (int slot = 1; slot <= P4_MAX_SLOTS; slot++) {
        bool occupied = false;
        for (int i = 0; i < ctx->occupied_count; i++) {
            if ((int)ctx->occupied[i] == slot) {
                occupied = true;
                break;
            }
        }
        if (occupied) {
            continue;
        }
        int n = snprintf(out + w, out_len - w, "%s%d", first ? "" : ", ", slot);
        if (n < 0 || (size_t)n >= out_len - w) {
            return;
        }
        w += (size_t)n;
        first = false;
    }
}

static void set_reply(chat_reply_t *out, chat_action_t action, const char *text) {
    out->action = action;
    (void)snprintf(out->reply, sizeof(out->reply), "%s", (text != NULL) ? text : "");
}

void chat_build_reply(const chat_query_t *query, const p4_context_t *ctx, chat_reply_t *out) {
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    out->action = CHAT_ACTION_REPLY;

    if (query == NULL) {
        set_reply(out, CHAT_ACTION_REPLY, "Toi chua hieu cau hoi. Ban hoi lai giup toi nhe.");
        return;
    }

    switch (query->intent) {
        case CHAT_INTENT_GREETING:
            set_reply(out, CHAT_ACTION_REPLY,
                      "Chao ban! Toi la tro ly bai do xe. Ban co the hoi: con may cho "
                      "trong, o nao dang trong, xe cua toi o dau, phi gui xe bao nhieu.");
            return;

        case CHAT_INTENT_HELP:
            set_reply(out, CHAT_ACTION_REPLY,
                      "Toi tra loi duoc: so cho trong, so do o do, tim xe theo bien so, "
                      "kiem tra the con han, phi gui xe, trang thai cong. Toi KHONG tu mo "
                      "cong — viec do chi admin lam.");
            return;

        case CHAT_INTENT_GOODBYE:
            set_reply(out, CHAT_ACTION_REPLY, "Cam on ban. Hen gap lai!");
            return;

        case CHAT_INTENT_FREE_SLOTS:
            if (ctx == NULL) {
                set_reply(out, CHAT_ACTION_REPLY,
                          "Toi chua nhan duoc du lieu bai do. Ban doi mot lat nhe.");
                return;
            }
            {
                char text[CHAT_MAX_REPLY];
                (void)snprintf(text, sizeof(text), "Hien con %d/%d cho trong.", ctx->free_slots,
                               P4_MAX_SLOTS);
                set_reply(out, CHAT_ACTION_REPLY, text);
            }
            return;

        case CHAT_INTENT_SLOT_MAP:
            if (ctx == NULL) {
                set_reply(out, CHAT_ACTION_REPLY,
                          "Toi chua nhan duoc du lieu bai do. Ban doi mot lat nhe.");
                return;
            }
            {
                char occ[64];
                char free_list[64];
                join_occupied(ctx, occ, sizeof(occ));
                join_free(ctx, free_list, sizeof(free_list));
                char text[CHAT_MAX_REPLY];
                (void)snprintf(text, sizeof(text), "O dang co xe: %s. O con trong: %s.",
                               occ[0] != '\0' ? occ : "khong co", free_list[0] != '\0' ? free_list : "khong con");
                set_reply(out, CHAT_ACTION_REPLY, text);
            }
            return;

        case CHAT_INTENT_GATE_STATUS:
            if (ctx == NULL) {
                set_reply(out, CHAT_ACTION_REPLY,
                          "Toi chua nhan duoc du lieu bai do. Ban doi mot lat nhe.");
                return;
            }
            set_reply(out, CHAT_ACTION_REPLY, ctx->gate_open ? "Cong dang MO." : "Cong dang DONG.");
            return;

        case CHAT_INTENT_FEE:
            set_reply(out, CHAT_ACTION_REPLY,
                      "Phi gui xe tinh theo bang gia cua bai. Toi chua duoc cap bang gia nen "
                      "khong the bao so tien cu the — ban xem bang gia o quay hoac ung dung.");
            return;

        case CHAT_INTENT_OPEN_GATE:
            /*
             * Tu choi co chu dich: chatbot khong phai kenh dieu khien cong.
             * Cong chi mo qua RFID / OCR / admin — de lai vet kiem toan.
             */
            set_reply(out, CHAT_ACTION_REFUSE,
                      "Toi khong duoc phep mo cong. Cong tu mo khi quet the hoac nhan dien "
                      "bien so; neu can mo bang tay, admin dung Web Admin hoac quet the Master.");
            return;

        case CHAT_INTENT_FIND_CAR:
            if (query->plate[0] == '\0') {
                set_reply(out, CHAT_ACTION_REPLY,
                          "Ban cho toi biet bien so xe (vi du 51A12345) thi toi moi tim duoc.");
                return;
            }
            out->action = CHAT_ACTION_NEED_TOOL;
            out->tool = P4_TOOL_GET_SESSION;
            (void)snprintf(out->arg, sizeof(out->arg), "%s", query->plate);
            return;

        case CHAT_INTENT_CHECK_CARD:
            if (query->card[0] == '\0') {
                set_reply(out, CHAT_ACTION_REPLY,
                          "Ban cho toi ma the (vi du: the 1234) thi toi moi kiem tra duoc.");
                return;
            }
            out->action = CHAT_ACTION_NEED_TOOL;
            out->tool = P4_TOOL_CHECK_CARD;
            (void)snprintf(out->arg, sizeof(out->arg), "%s", query->card);
            return;

        default:
            set_reply(out, CHAT_ACTION_REPLY,
                      "Toi chua hieu y ban. Ban thu hoi: con may cho trong, o nao dang trong, "
                      "xe cua toi o dau, phi gui xe, trang thai cong.");
            return;
    }
}

/** Doc mot truong so nguyen tu JSON phang: "key":123. */
static bool json_int(const char *json, const char *key, long *out) {
    char pattern[32];
    int pn = snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    if (pn < 0 || (size_t)pn >= sizeof(pattern)) {
        return false;
    }
    const char *at = strstr(json, pattern);
    if (at == NULL) {
        return false;
    }
    const char *v = strchr(at + (size_t)pn, ':');
    if (v == NULL) {
        return false;
    }
    v++;
    while (*v == ' ') {
        v++;
    }
    char *end = NULL;
    long parsed = strtol(v, &end, 10);
    if (end == v) {
        return false;
    }
    *out = parsed;
    return true;
}

/** Doc mot truong chuoi tu JSON phang: "key":"value". */
static bool json_str(const char *json, const char *key, char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return false;
    }
    out[0] = '\0';
    char pattern[32];
    int pn = snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    if (pn < 0 || (size_t)pn >= sizeof(pattern)) {
        return false;
    }
    const char *at = strstr(json, pattern);
    if (at == NULL) {
        return false;
    }
    const char *v = strchr(at + (size_t)pn, ':');
    if (v == NULL) {
        return false;
    }
    v++;
    while (*v == ' ') {
        v++;
    }
    if (*v != '"') {
        return false;
    }
    v++;
    size_t i = 0;
    while (*v != '\0' && *v != '"') {
        if (i + 1 >= out_len) {
            return false;
        }
        out[i++] = *v++;
    }
    out[i] = '\0';
    return true;
}

void chat_build_reply_with_tool(const chat_query_t *query, const p4_context_t *ctx, bool ok,
                                const char *data, chat_reply_t *out) {
    if (out == NULL) {
        return;
    }
    if (query == NULL || query->intent == CHAT_INTENT_UNKNOWN) {
        memset(out, 0, sizeof(*out));
        set_reply(out, CHAT_ACTION_REPLY, "Toi chua hieu cau hoi. Ban hoi lai giup toi nhe.");
        return;
    }

    /* Intent khong can tool: dung lai nhanh thong thuong. */
    if (query->intent != CHAT_INTENT_FIND_CAR && query->intent != CHAT_INTENT_CHECK_CARD) {
        chat_build_reply(query, ctx, out);
        return;
    }

    memset(out, 0, sizeof(*out));
    out->action = CHAT_ACTION_REPLY;

    if (!ok || data == NULL || data[0] == '\0') {
        if (query->intent == CHAT_INTENT_FIND_CAR) {
            set_reply(out, CHAT_ACTION_REPLY,
                      "Toi chua tra cuu duoc phien gui xe nay. Ban kiem tra lai bien so, hoac "
                      "hoi nhan vien bai xe.");
        } else {
            set_reply(out, CHAT_ACTION_REPLY,
                      "Toi chua kiem tra duoc the nay. Ban hoi nhan vien bai xe de duoc ho tro.");
        }
        return;
    }

    if (query->intent == CHAT_INTENT_FIND_CAR) {
        long slot = 0;
        char plate[CHAT_MAX_PLATE];
        long fee = 0;
        bool has_slot = json_int(data, "slot_index", &slot);
        bool has_plate = json_str(data, "plate", plate, sizeof(plate));
        bool has_fee = json_int(data, "fee_vnd", &fee);

        char text[CHAT_MAX_REPLY];
        if (has_slot) {
            (void)snprintf(text, sizeof(text), "Xe %s dang o vi tri so %ld.",
                           has_plate ? plate : query->plate, slot);
        } else if (has_plate) {
            (void)snprintf(text, sizeof(text), "Tim thay phien cua xe %s nhung chua xac dinh duoc o.",
                           plate);
        } else {
            (void)snprintf(text, sizeof(text),
                           "Khong tim thay xe %s trong bai. Ban kiem tra lai bien so nhe.",
                           query->plate);
        }
        if (has_slot && has_fee && fee > 0) {
            size_t w = strlen(text);
            (void)snprintf(text + w, sizeof(text) - w, " Phi hien tai: %ld VND.", fee);
        }
        set_reply(out, CHAT_ACTION_REPLY, text);
        return;
    }

    /* CHECK_CARD */
    {
        bool active = strstr(data, "\"active\":true") != NULL;
        char holder[48];
        bool has_holder = json_str(data, "holder", holder, sizeof(holder));
        char text[CHAT_MAX_REPLY];
        if (active) {
            if (has_holder && holder[0] != '\0') {
                (void)snprintf(text, sizeof(text), "The %s con hieu luc (chu the: %s).",
                               query->card, holder);
            } else {
                (void)snprintf(text, sizeof(text), "The %s con hieu luc.", query->card);
            }
        } else {
            (void)snprintf(text, sizeof(text),
                           "The %s khong con hieu luc hoac khong ton tai. Ban lien he quan ly bai.",
                           query->card);
        }
        set_reply(out, CHAT_ACTION_REPLY, text);
    }
}
