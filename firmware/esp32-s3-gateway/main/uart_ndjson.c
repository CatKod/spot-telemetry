/**
 * @file uart_ndjson.c
 * @brief Parser/serializer NDJSON cho UART 115200 — portable C.
 *
 * JSON parser viet tay, chi ho tro subset can dung cho contract:
 *   object, string, number, boolean, null, array (chi array so).
 * Tra ve NULL neu gap thu khong ho tro.
 */

#include "uart_ndjson.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "parking_core.h"

/* --------------------------------------------------------------------- */
/* Helper tach JSON                                                      */
/* --------------------------------------------------------------------- */

/**
 * Tim `"key"` trong `json` va tra ve con tro toi dau value (sau dau ':').
 * Chi kiem tra key o cap goc (khong quet sau dau ',' o cap sau) — du cho
 * contract hien tai, cac object deu phang.
 */
static const char *json_find_value(const char *json, const char *key) {
    size_t key_len = strlen(key);
    const char *p = json;

    /* Bo qua dau '{' va khoang trang. */
    while (*p == ' ' || *p == '{') {
        p++;
    }

    while (*p != '\0' && *p != '}') {
        if (*p != '"') {
            /* Bo qua den dau 'chuoi' tiep theo hoac ket thuc object. */
            while (*p != '\0' && *p != '"' && *p != '}') {
                p++;
            }
            if (*p == '\0' || *p == '}') {
                break;
            }
        }

        const char *kstart = p + 1; /* sau dau '"' */
        const char *kend = strchr(kstart, '"');
        if (kend == NULL) {
            return NULL;
        }
        size_t len = (size_t)(kend - kstart);
        if (len == key_len && strncmp(kstart, key, key_len) == 0) {
            const char *v = kend + 1;
            while (*v == ' ' || *v == ':') {
                v++;
            }
            return (*v == '\0') ? NULL : v;
        }

        /* Key khac -> bo qua ca value cua no (ke ca string co dau ',' ben trong). */
        p = kend + 1;
        while (*p == ' ' || *p == ':') {
            p++;
        }
        if (*p == '"') {
            /* Value la string -> nhay qua den dau '"' ket thuc (bo qua escape). */
            p++;
            while (*p != '\0' && *p != '"') {
                p += (*p == '\\' && p[1] != '\0') ? 2 : 1;
            }
            if (*p == '\0') {
                return NULL;
            }
            p++; /* qua dau '"' ket thuc */
        } else if (*p == '{' || *p == '[') {
            /* Value la object/array -> nhay qua bang dem cap. */
            char open = *p;
            char close = (open == '{') ? '}' : ']';
            int depth = 0;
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
            /* Value la so/boolean/null -> den dau ',' hoac '}'. */
            while (*p != '\0' && *p != ',' && *p != '}') {
                p++;
            }
        }

        /* Den dau ',' o cap hien tai. */
        while (*p == ' ' || *p == ',') {
            p++;
        }
    }
    return NULL;
}

/** Doc chuoi JSON (voi dau " ") vao `out`. Tra false neu khong phai chuoi hop le. */
static bool json_get_string(const char *json, const char *key, char *out, size_t out_len) {
    const char *v = json_find_value(json, key);
    if (v == NULL || *v != '"') {
        return false;
    }
    v++;
    size_t i = 0;
    while (*v != '\0' && *v != '"') {
        if (i + 1 < out_len) {
            out[i++] = *v;
        }
        v++;
    }
    out[i] = '\0';
    return (*v == '"');
}

/** Doc so nguyen (long). */
static bool json_get_long(const char *json, const char *key, long *out) {
    const char *v = json_find_value(json, key);
    if (v == NULL) {
        return false;
    }
    char *end = NULL;
    long value = strtol(v, &end, 10);
    if (end == v) {
        return false;
    }
    *out = value;
    return true;
}

/** Doc so nguyen (int). */
static bool json_get_int(const char *json, const char *key, int *out) {
    long value = 0;
    if (!json_get_long(json, key, &value)) {
        return false;
    }
    *out = (int)value;
    return true;
}

/** Doc so thuc (float). */
static bool json_get_float(const char *json, const char *key, float *out) {
    const char *v = json_find_value(json, key);
    if (v == NULL) {
        return false;
    }
    char *end = NULL;
    double value = strtod(v, &end);
    if (end == v) {
        return false;
    }
    *out = (float)value;
    return true;
}

/** Doc boolean. */
static bool json_get_bool(const char *json, const char *key, bool *out) {
    const char *v = json_find_value(json, key);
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
 * Doc array so (chi so nguyen). Vi du `occupied":[1,2,3]`.
 * @return so phan tu doc duoc, -1 neu khong phai array.
 */
static int json_get_int_array(const char *json, const char *key, uint8_t *out, int max_out) {
    const char *v = json_find_value(json, key);
    if (v == NULL || *v != '[') {
        return -1;
    }
    v++;
    int count = 0;
    while (*v != '\0' && *v != ']') {
        if (*v >= '0' && *v <= '9') {
            if (count < max_out) {
                out[count] = (uint8_t)(*v - '0');
                /* Doc them phan chu so (neu co) — bo qua vi contract chi dung 1..10. */
                while (*v >= '0' && *v <= '9') {
                    v++;
                }
                count++;
            }
        } else {
            v++;
        }
    }
    return count;
}

/* --------------------------------------------------------------------- */
/* Parse                                                                  */
/* --------------------------------------------------------------------- */

bool ndjson_parse_line(const char *line, ndjson_frame_t *out) {
    if (line == NULL || out == NULL) {
        return false;
    }
    memset(out, 0, sizeof(*out));

    /* Bo khoang trang dau/cuoi. */
    while (*line == ' ' || *line == '\r' || *line == '\t') {
        line++;
    }
    size_t len = strlen(line);
    while (len > 0 && (line[len - 1] == ' ' || line[len - 1] == '\r' || line[len - 1] == '\t')) {
        len--;
    }
    if (len == 0 || line[0] != '{') {
        return false;
    }

    char type[24];
    if (!json_get_string(line, "type", type, sizeof(type))) {
        return false;
    }

    if (strcmp(type, "slots") == 0) {
        out->type = NDJSON_SLOTS;
        if (!json_get_string(line, "mask", out->mask, sizeof(out->mask))) {
            return false;
        }
        if (!json_get_int(line, "free", &out->free_count)) {
            return false;
        }
        /* Contract: mask phai dung 10 ky tu '0'/'1'. */
        if (strlen(out->mask) != (size_t)PARKING_SLOT_COUNT) {
            return false;
        }
        for (size_t i = 0; i < (size_t)PARKING_SLOT_COUNT; i++) {
            if (out->mask[i] != '0' && out->mask[i] != '1') {
                return false;
            }
        }
        return true;
    }
    if (strcmp(type, "gate_trigger") == 0) {
        out->type = NDJSON_GATE_TRIGGER;
        if (!json_get_bool(line, "present", &out->present)) {
            return false;
        }
        out->has_distance = json_get_int(line, "distance_cm", &out->distance_cm);
        return true;
    }
    if (strcmp(type, "rfid") == 0) {
        out->type = NDJSON_RFID;
        if (!json_get_string(line, "uid", out->uid, sizeof(out->uid))) {
            return false;
        }
        if (!json_get_string(line, "dir", out->dir, sizeof(out->dir))) {
            return false;
        }
        return true;
    }
    if (strcmp(type, "heartbeat") == 0) {
        out->type = NDJSON_HEARTBEAT;
        out->has_uptime = json_get_long(line, "uptime_sec", &out->uptime_sec);
        json_get_string(line, "err", out->err, sizeof(out->err));
        return true;
    }
    if (strcmp(type, "cmd") == 0) {
        out->type = NDJSON_CMD;
        if (!json_get_string(line, "servo", out->servo, sizeof(out->servo))) {
            return false;
        }
        json_get_string(line, "tft_msg", out->tft_msg, sizeof(out->tft_msg));
        json_get_string(line, "tft_color", out->tft_color, sizeof(out->tft_color));
        out->has_hold_ms = json_get_long(line, "hold_ms", &out->hold_ms);
        json_get_string(line, "cmd_id", out->cmd_id, sizeof(out->cmd_id));
        return true;
    }
    if (strcmp(type, "heartbeat_ack") == 0) {
        out->type = NDJSON_HEARTBEAT_ACK;
        out->has_uptime = json_get_long(line, "uptime_sec", &out->uptime_sec);
        return true;
    }
    if (strcmp(type, "capture") == 0) {
        out->type = NDJSON_CAPTURE;
        if (!json_get_string(line, "req_id", out->req_id, sizeof(out->req_id))) {
            return false;
        }
        json_get_bool(line, "flash", &out->flash);
        return true;
    }
    if (strcmp(type, "ocr_result") == 0) {
        out->type = NDJSON_OCR_RESULT;
        if (!json_get_string(line, "req_id", out->req_id, sizeof(out->req_id))) {
            return false;
        }
        if (!json_get_string(line, "plate", out->plate, sizeof(out->plate))) {
            return false;
        }
        out->has_conf = json_get_float(line, "conf", &out->conf);
        return true;
    }
    if (strcmp(type, "ocr_error") == 0) {
        out->type = NDJSON_OCR_ERROR;
        if (!json_get_string(line, "req_id", out->req_id, sizeof(out->req_id))) {
            return false;
        }
        if (!json_get_string(line, "error", out->error, sizeof(out->error))) {
            return false;
        }
        out->timeout = json_get_bool(line, "timeout", &out->timeout);
        return true;
    }
    if (strcmp(type, "ctx") == 0) {
        out->type = NDJSON_CTX;
        if (!json_get_int(line, "free", &out->free_ctx)) {
            return false;
        }
        out->occupied_count = json_get_int_array(line, "occupied", out->occupied,
                                                 PARKING_NDJSON_MAX_OCCUPIED);
        if (out->occupied_count < 0) {
            out->occupied_count = 0;
        }
        if (!json_get_string(line, "gate", out->gate, sizeof(out->gate))) {
            return false;
        }
        return true;
    }
    if (strcmp(type, "tool_req") == 0) {
        out->type = NDJSON_TOOL_REQ;
        if (!json_get_string(line, "tool", out->tool, sizeof(out->tool))) {
            return false;
        }
        json_get_string(line, "arg", out->arg, sizeof(out->arg));
        json_get_string(line, "req_id", out->req_id, sizeof(out->req_id));
        return true;
    }
    if (strcmp(type, "tool_res") == 0) {
        out->type = NDJSON_TOOL_RES;
        if (!json_get_string(line, "req_id", out->req_id, sizeof(out->req_id))) {
            return false;
        }
        if (!json_get_bool(line, "ok", &out->ok)) {
            return false;
        }
        return true;
    }

    out->type = NDJSON_UNKNOWN;
    return false;
}

/* --------------------------------------------------------------------- */
/* Serialize                                                              */
/* --------------------------------------------------------------------- */

size_t ndjson_build_slots(char *out, size_t out_len, const char *mask, int free_count) {
    if (out == NULL || mask == NULL) {
        return 0;
    }
    int n = snprintf(out, out_len, "{\"type\":\"slots\",\"mask\":\"%s\",\"free\":%d}", mask,
                     free_count);
    return (n < 0 || (size_t)n >= out_len) ? 0 : (size_t)n;
}

size_t ndjson_build_gate_trigger(char *out, size_t out_len, bool present, bool has_distance,
                                 int distance_cm) {
    if (out == NULL) {
        return 0;
    }
    int n;
    if (has_distance) {
        n = snprintf(out, out_len,
                     "{\"type\":\"gate_trigger\",\"present\":%s,\"distance_cm\":%d}",
                     present ? "true" : "false", distance_cm);
    } else {
        n = snprintf(out, out_len, "{\"type\":\"gate_trigger\",\"present\":%s}",
                     present ? "true" : "false");
    }
    return (n < 0 || (size_t)n >= out_len) ? 0 : (size_t)n;
}

size_t ndjson_build_rfid(char *out, size_t out_len, const char *uid, const char *dir) {
    if (out == NULL || uid == NULL || dir == NULL) {
        return 0;
    }
    int n = snprintf(out, out_len, "{\"type\":\"rfid\",\"uid\":\"%s\",\"dir\":\"%s\"}", uid, dir);
    return (n < 0 || (size_t)n >= out_len) ? 0 : (size_t)n;
}

size_t ndjson_build_heartbeat(char *out, size_t out_len, long uptime_sec, const char *err) {
    if (out == NULL) {
        return 0;
    }
    if (err == NULL || err[0] == '\0') {
        int n = snprintf(out, out_len, "{\"type\":\"heartbeat\",\"uptime_sec\":%ld,\"err\":null}",
                         uptime_sec);
        return (n < 0 || (size_t)n >= out_len) ? 0 : (size_t)n;
    }
    int n = snprintf(out, out_len,
                     "{\"type\":\"heartbeat\",\"uptime_sec\":%ld,\"err\":\"%s\"}", uptime_sec, err);
    return (n < 0 || (size_t)n >= out_len) ? 0 : (size_t)n;
}

size_t ndjson_build_cmd(char *out, size_t out_len, const char *servo, const char *tft_msg,
                         const char *tft_color, bool has_hold_ms, long hold_ms,
                         const char *cmd_id) {
    if (out == NULL || servo == NULL) {
        return 0;
    }
    int n = snprintf(out, out_len,
                     "{\"type\":\"cmd\",\"servo\":\"%s\",\"tft_msg\":\"%s\",\"tft_color\":\"%s\"",
                     servo, (tft_msg != NULL) ? tft_msg : "",
                     (tft_color != NULL) ? tft_color : "WHITE");
    if (n < 0 || (size_t)n >= out_len) {
        return 0;
    }
    size_t len = (size_t)n;
    if (has_hold_ms) {
        int m = snprintf(out + len, out_len - len, ",\"hold_ms\":%ld", hold_ms);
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

/**
 * Serialize frame `capture` (S3 -> CAM).
 *
 * @return so byte da ghi (khong ke null terminator), 0 neu loi.
 */
size_t ndjson_build_capture(char *out, size_t out_len, const char *req_id, bool flash) {
    if (out == NULL || req_id == NULL) {
        return 0;
    }
    int n = snprintf(out, out_len,
                     "{\"type\":\"capture\",\"req_id\":\"%s\",\"flash\":%s}", req_id,
                     flash ? "true" : "false");
    if (n < 0 || (size_t)n >= out_len) {
        return 0;
    }
    return (size_t)n;
}

/**
 * Serialize frame `ocr_result` (CAM -> S3).
 */
size_t ndjson_build_ocr_result(char *out, size_t out_len, const char *req_id,
                               const char *plate, float conf) {
    if (out == NULL || req_id == NULL || plate == NULL) {
        return 0;
    }
    int n = snprintf(out, out_len,
                     "{\"type\":\"ocr_result\",\"req_id\":\"%s\",\"plate\":\"%s\","
                     "\"conf\":%.2f}",
                     req_id, plate, (double)conf);
    if (n < 0 || (size_t)n >= out_len) {
        return 0;
    }
    return (size_t)n;
}

/**
 * Serialize frame `ocr_error` (CAM -> S3).
 */
size_t ndjson_build_ocr_error(char *out, size_t out_len, const char *req_id,
                              const char *error) {
    if (out == NULL || req_id == NULL || error == NULL) {
        return 0;
    }
    int n = snprintf(out, out_len,
                     "{\"type\":\"ocr_error\",\"req_id\":\"%s\",\"error\":\"%s\"}",
                     req_id, error);
    if (n < 0 || (size_t)n >= out_len) {
        return 0;
    }
    return (size_t)n;
}
