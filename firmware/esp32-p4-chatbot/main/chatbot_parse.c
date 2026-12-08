/**
 * @file chatbot_parse.c
 * @brief Parse `ctx` va `tool_res` bang quet chuoi — portable C.
 *
 * Khong keo thu vien JSON vao firmware P4: hai frame nay co shape co dinh, va
 * `tool_res.data` duoc giu nguyen van de tang reply tu doc truong no can.
 */

#include "chatbot_parse.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/** Con tro toi gia tri (sau dau ':') cua khoa. NULL neu khong co. */
static const char *find_value(const char *json, const char *key) {
    if (json == NULL || key == NULL) {
        return NULL;
    }
    char pattern[32];
    int pn = snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    if (pn < 0 || (size_t)pn >= sizeof(pattern)) {
        return NULL;
    }
    const char *at = strstr(json, pattern);
    if (at == NULL) {
        return NULL;
    }
    const char *v = at + (size_t)pn;
    while (*v == ' ' || *v == '\t') {
        v++;
    }
    if (*v != ':') {
        return NULL;
    }
    v++;
    while (*v == ' ' || *v == '\t') {
        v++;
    }
    return v;
}

static bool read_string(const char *json, const char *key, char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return false;
    }
    out[0] = '\0';
    const char *v = find_value(json, key);
    if (v == NULL || *v != '"') {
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
    if (*v != '"') {
        return false;
    }
    out[i] = '\0';
    return true;
}

static bool read_long(const char *json, const char *key, long *out) {
    const char *v = find_value(json, key);
    if (v == NULL || out == NULL) {
        return false;
    }
    char *end = NULL;
    long parsed = strtol(v, &end, 10);
    if (end == v) {
        return false;
    }
    *out = parsed;
    return true;
}

static bool read_bool(const char *json, const char *key, bool *out) {
    const char *v = find_value(json, key);
    if (v == NULL || out == NULL) {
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

bool chat_parse_ctx(const char *line, p4_context_t *out) {
    if (line == NULL || out == NULL) {
        return false;
    }
    char type[16];
    if (!read_string(line, "type", type, sizeof(type)) || strcmp(type, "ctx") != 0) {
        return false;
    }

    long free_slots = 0;
    if (read_long(line, "free", &free_slots)) {
        out->free_slots = (int)free_slots;
    }

    char gate[8];
    if (read_string(line, "gate", gate, sizeof(gate))) {
        out->gate_open = (strcmp(gate, "OPEN") == 0);
    }

    /* occupied: mang so o 1..10 (contract), khong phai chi so 0..9. */
    const char *v = find_value(line, "occupied");
    if (v != NULL && *v == '[') {
        out->occupied_count = 0;
        v++;
        while (*v != '\0' && *v != ']') {
            while (*v == ' ' || *v == ',') {
                v++;
            }
            if (*v == ']' || *v == '\0') {
                break;
            }
            char *end = NULL;
            long slot = strtol(v, &end, 10);
            if (end == v) {
                break; /* khong phai so: bo qua phan con lai */
            }
            v = end;
            if (slot >= 1 && slot <= P4_MAX_SLOTS && out->occupied_count < P4_MAX_SLOTS) {
                out->occupied[out->occupied_count++] = (uint8_t)slot;
            }
        }
    }
    return true;
}

bool chat_parse_tool_res(const char *line, char *out_req_id, size_t req_len, bool *out_ok,
                         char *out_data, size_t data_len) {
    if (line == NULL) {
        return false;
    }
    if (out_req_id != NULL && req_len > 0) {
        out_req_id[0] = '\0';
    }
    if (out_data != NULL && data_len > 0) {
        out_data[0] = '\0';
    }
    if (out_ok != NULL) {
        *out_ok = false;
    }

    char type[16];
    if (!read_string(line, "type", type, sizeof(type)) || strcmp(type, "tool_res") != 0) {
        return false;
    }

    char req_id[P4_MAX_REQ_ID];
    if (!read_string(line, "req_id", req_id, sizeof(req_id)) || req_id[0] == '\0') {
        return false;
    }
    if (out_req_id != NULL && req_len > 0) {
        (void)snprintf(out_req_id, req_len, "%s", req_id);
    }

    bool ok = false;
    (void)read_bool(line, "ok", &ok);
    if (out_ok != NULL) {
        *out_ok = ok;
    }

    /*
     * `data` la JSON long nhau nen khong the cat theo dau phay. Duyet dau
     * ngoac de tim phan tu dong, giu nguyen van de tang reply tu doc.
     */
    if (out_data != NULL && data_len > 0) {
        const char *v = find_value(line, "data");
        if (v != NULL) {
            if (*v == '{' || *v == '[') {
                char open = *v;
                char close = (open == '{') ? '}' : ']';
                int depth = 0;
                bool in_string = false;
                bool escape = false;
                size_t i = 0;
                const char *p = v;
                for (; *p != '\0'; p++) {
                    char c = *p;
                    if (in_string) {
                        if (escape) {
                            escape = false;
                        } else if (c == '\\') {
                            escape = true;
                        } else if (c == '"') {
                            in_string = false;
                        }
                    } else if (c == '"') {
                        in_string = true;
                    } else if (c == open) {
                        depth++;
                    } else if (c == close) {
                        depth--;
                    }
                    if (i + 1 < data_len) {
                        out_data[i++] = c;
                    } else {
                        break;
                    }
                    if (depth == 0) {
                        p++;
                        break;
                    }
                }
                out_data[i] = '\0';
                return i > 0;
            }
            if (strncmp(v, "null", 4) == 0) {
                (void)snprintf(out_data, data_len, "%s", "");
                return true;
            }
        }
    }
    return true;
}
