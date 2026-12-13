/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file p4_ctx_link.c
 * @brief Parse/serialize NDJSON cho UART2 <-> ESP32-S3. Thuan C, khong IDF.
 *
 * Contract: `contracts/uart-protocol/s3-p4.schema.json`.
 *
 * Parser viet tay, cung ly do nhu `uart_ndjson.c` ben S3: contract chi can
 * object phang + mot array so, keo theo mot thu vien JSON vao firmware 13 MB
 * model de tiet kiem 3 KB la doi khong dang. Kieu tra ve la "tim value theo
 * key o cap goc", y het ben S3, de hai dau cung doc mot kieu JSON.
 */

#include "p4_ctx_link.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* ------------------------------------------------------------------ parse */

/**
 * Tim value cua `key` o cap goc cua object `json`.
 *
 * Tra ve con tro toi byte dau tien cua value. Value long nhau (object/array)
 * duoc nhay qua bang dem cap, nen mot `"free"` nam trong `data` khong bi nham
 * voi `"free"` cua ctx.
 */
static const char *json_value(const char *json, const char *key) {
    size_t      klen = strlen(key);
    const char *p    = json;

    while (*p == ' ' || *p == '{') {
        p++;
    }

    while (*p != '\0' && *p != '}') {
        const char *kstart;
        const char *kend;

        if (*p != '"') {
            while (*p != '\0' && *p != '"' && *p != '}') {
                p++;
            }
            if (*p == '\0' || *p == '}') {
                break;
            }
        }

        kstart = p + 1;
        kend   = strchr(kstart, '"');
        if (kend == NULL) {
            return NULL;
        }

        if ((size_t)(kend - kstart) == klen && strncmp(kstart, key, klen) == 0) {
            const char *v = kend + 1;
            while (*v == ' ' || *v == ':') {
                v++;
            }
            return (*v == '\0') ? NULL : v;
        }

        /* Key khac: nhay qua value cua no. */
        p = kend + 1;
        while (*p == ' ' || *p == ':') {
            p++;
        }
        if (*p == '"') {
            p++;
            while (*p != '\0' && *p != '"') {
                p += (*p == '\\' && p[1] != '\0') ? 2 : 1;
            }
            if (*p == '\0') {
                return NULL;
            }
            p++;
        } else if (*p == '{' || *p == '[') {
            char open  = *p;
            char close = (open == '{') ? '}' : ']';
            int  depth = 0;

            while (*p != '\0') {
                if (*p == '"') {
                    p++;
                    while (*p != '\0' && *p != '"') {
                        p += (*p == '\\' && p[1] != '\0') ? 2 : 1;
                    }
                    if (*p == '\0') {
                        return NULL;
                    }
                } else if (*p == open) {
                    depth++;
                } else if (*p == close) {
                    depth--;
                    if (depth == 0) {
                        p++;
                        break;
                    }
                }
                p++;
            }
        } else {
            while (*p != '\0' && *p != ',' && *p != '}') {
                p++;
            }
        }

        while (*p == ' ' || *p == ',') {
            p++;
        }
    }
    return NULL;
}

static bool get_string(const char *json, const char *key, char *out, size_t cap) {
    const char *v = json_value(json, key);
    size_t      i = 0;

    if (v == NULL || *v != '"' || cap == 0) {
        return false;
    }
    v++;
    while (*v != '\0' && *v != '"') {
        if (i + 1 < cap) {
            out[i++] = *v;
        }
        v++;
    }
    out[i] = '\0';
    return *v == '"';
}

static bool get_long(const char *json, const char *key, long *out) {
    const char *v   = json_value(json, key);
    char       *end = NULL;
    long        v2;

    if (v == NULL) {
        return false;
    }
    v2 = strtol(v, &end, 10);
    if (end == v) {
        return false;
    }
    *out = v2;
    return true;
}

static bool get_int(const char *json, const char *key, int *out) {
    long v = 0;

    if (!get_long(json, key, &v)) {
        return false;
    }
    *out = (int)v;
    return true;
}

static bool get_bool(const char *json, const char *key, bool *out) {
    const char *v = json_value(json, key);

    if (v == NULL) {
        return false;
    }
    if (strncmp(v, "true", 4) == 0) {
        *out = true;
        return true;
    }
    if (strncmp(v, "false", 5) == 0) {
        *out = false;
        return true;
    }
    return false;
}

/**
 * Doc array so nguyen 1..10 (truong `occupied`).
 *
 * Gia tri ngoai 1..10 bi BO QUA chu khong lam hong ca frame: contract ghi
 * `minimum:1, maximum:10`, nen mot phan tu sai la S3 gui loi, khong phai P4
 * phai tu choi ca trang thai bai. Bo qua phan tu do van giu duoc 9 o con lai.
 */
static int get_slot_array(const char *json, const char *key, uint8_t *out, size_t max_out) {
    const char *v = json_value(json, key);
    int         count = 0;

    if (v == NULL || *v != '[') {
        return 0;
    }
    v++;
    while (*v != '\0' && *v != ']') {
        if (*v >= '0' && *v <= '9') {
            int n = 0;

            while (*v >= '0' && *v <= '9') {
                n = n * 10 + (*v - '0');
                v++;
            }
            if (n >= 1 && n <= P4_LINK_SLOT_COUNT && (size_t)count < max_out) {
                out[count++] = (uint8_t)n;
            }
        } else {
            v++;
        }
    }
    return count;
}

/**
 * `recent_in` la array object (`{"plate":..,"time_in":..}`) nen chi lay bien so
 * cua phan tu CUOI — cau hoi cua nguoi dung luon la "toi vua gui xe luc nao",
 * va S3 day mang theo thu tu thoi gian tang dan.
 */
static void get_recent_last_plate(const char *json, p4_ctx_t *ctx) {
    const char *v = json_value(json, "recent_in");
    const char *last_plate = NULL;
    int         count = 0;

    if (v == NULL || *v != '[') {
        return;
    }
    v++;
    while (*v != '\0' && *v != ']') {
        if (*v == '{') {
            const char *close = strchr(v, '}');
            const char *p;

            if (close == NULL) {
                break;
            }
            p = strstr(v, "\"plate\":\"");
            if (p != NULL && p < close) {
                last_plate = p + strlen("\"plate\":\"");
            }
            count++;
            v = close + 1;
        } else {
            v++;
        }
    }
    ctx->recent_count = count > 5 ? 5 : count;

    if (last_plate != NULL) {
        size_t i = 0;

        while (last_plate[i] != '\0' && last_plate[i] != '"' &&
               i + 1 < sizeof(ctx->recent_plate)) {
            ctx->recent_plate[i] = last_plate[i];
            i++;
        }
        ctx->recent_plate[i] = '\0';
    }
}

void p4_ctx_reset(p4_ctx_t *ctx) {
    if (ctx != NULL) {
        memset(ctx, 0, sizeof(*ctx));
    }
}

static bool parse_ctx(const char *line, p4_ctx_t *out) {
    char gate[8] = "";
    int  free_count;

    if (!get_int(line, "free", &free_count)) {
        return false;
    }
    if (!get_string(line, "gate", gate, sizeof(gate))) {
        return false;
    }

    p4_ctx_reset(out);
    out->valid          = true;
    out->free_count     = free_count < 0 ? 0 : (free_count > P4_LINK_SLOT_COUNT ? P4_LINK_SLOT_COUNT : free_count);
    out->occupied_count = get_slot_array(line, "occupied", out->occupied, P4_LINK_SLOT_COUNT);
    out->gate_open      = strcmp(gate, "OPEN") == 0;
    if (!get_long(line, "ts", &out->ts)) {
        out->ts = 0;
    }
    get_recent_last_plate(line, out);
    return true;
}

static bool parse_tool_res(const char *line, p4_link_msg_t *out) {
    const char *data;

    if (!get_string(line, "req_id", out->req_id, sizeof(out->req_id))) {
        return false;
    }
    if (!get_bool(line, "ok", &out->ok)) {
        return false;
    }

    /* `data` la object long nhau: `json_value` chi tra ve dau object, con cac
     * truong ben trong phai tim rieng tren chinh chuoi con do. Tim tren ca
     * dong cung duoc, nhung lam vay thi mot truong khac ten `free` o cap goc
     * (khong co trong contract, nhung van co the xay ra) se bi nham. */
    data = json_value(line, "data");
    out->has_data_free = false;
    out->reason[0]     = '\0';
    if (data != NULL && *data == '{') {
        out->has_data_free = get_int(data, "free", &out->data_free);
        (void)get_string(data, "reason", out->reason, sizeof(out->reason));
    }
    return true;
}

bool p4_link_parse(const char *line, p4_link_msg_t *out) {
    char type[24];

    if (line == NULL || out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));
    p4_ctx_reset(&out->ctx);

    while (*line == ' ' || *line == '\t') {
        line++;
    }
    if (*line != '{') {
        return false;
    }
    if (!get_string(line, "type", type, sizeof(type))) {
        return false;
    }

    if (strcmp(type, "ctx") == 0) {
        if (!parse_ctx(line, &out->ctx)) {
            return false;
        }
        out->type = P4_LINK_MSG_CTX;
        return true;
    }
    if (strcmp(type, "tool_res") == 0) {
        if (!parse_tool_res(line, out)) {
            return false;
        }
        out->type = P4_LINK_MSG_TOOL_RES;
        return true;
    }

    /* `tool_req` va moi thu khac: khong phai frame S3->P4. Im lang bo qua —
     * in log o day se ngap console vi UART2 chia se voi nhieu thu.
     */
    out->type = P4_LINK_MSG_NONE;
    return false;
}

/* -------------------------------------------------------------- serialize */

bool p4_link_tool_valid(const char *tool) {
    if (tool == NULL) {
        return false;
    }
    return strcmp(tool, "GET_SLOTS") == 0 || strcmp(tool, "CHECK_CARD") == 0 ||
           strcmp(tool, "GET_SESSION") == 0;
}

size_t p4_link_build_tool_req(char *out, size_t out_len, const char *tool, const char *arg,
                              const char *req_id) {
    int n;

    if (out == NULL || out_len == 0 || req_id == NULL || req_id[0] == '\0') {
        return 0;
    }
    if (!p4_link_tool_valid(tool)) {
        return 0;
    }

    if (arg != NULL && arg[0] != '\0') {
        n = snprintf(out, out_len,
                     "{\"type\":\"tool_req\",\"tool\":\"%s\",\"arg\":\"%s\",\"req_id\":\"%s\"}",
                     tool, arg, req_id);
    } else {
        n = snprintf(out, out_len,
                     "{\"type\":\"tool_req\",\"tool\":\"%s\",\"arg\":null,\"req_id\":\"%s\"}",
                     tool, req_id);
    }
    if (n < 0 || (size_t)n >= out_len) {
        return 0;
    }
    return (size_t)n;
}

bool p4_link_take_line(char *buf, size_t *len, char *out, size_t cap) {
    size_t n;
    size_t i;
    size_t take;

    if (buf == NULL || len == NULL || out == NULL || cap == 0) {
        return false;
    }

    for (n = 0; n < *len; n++) {
        if (buf[n] == '\n') {
            break;
        }
    }
    if (n == *len) {
        return false;  /* chua co dong nao hoan chinh */
    }

    take = n;
    while (take > 0 && (buf[take - 1] == '\r' || buf[take - 1] == ' ')) {
        take--;
    }
    if (take >= cap) {
        take = cap - 1;  /* frame dai hon buffer: cat, va ben goi thay parse fail */
    }
    for (i = 0; i < take; i++) {
        out[i] = buf[i];
    }
    out[i] = '\0';

    memmove(buf, buf + n + 1, *len - n - 1);
    *len -= n + 1;
    return true;
}
