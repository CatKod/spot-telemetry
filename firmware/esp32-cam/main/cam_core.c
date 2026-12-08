/**
 * @file cam_core.c
 * @brief Logic OCR stub cua ESP32-CAM — portable C.
 */

#include "cam_core.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

/* ---- Doc JSON phang ------------------------------------------------------
 *
 * Frame `capture` do S3 gui sang chi co 3 truong phang, nen khong keo thu vien
 * JSON nao vao firmware. Cac helper duoi day tim gia tri theo ten khoa, dung
 * cach quet chuoi — du cho contract hien tai, va test host kiem chung.
 */

/** Con tro toi gia tri (ngay sau dau ':') cua khoa `key`, NULL neu khong co. */
static const char *json_value(const char *line, const char *key) {
    if (line == NULL || key == NULL) {
        return NULL;
    }
    char pattern[24];
    int pn = snprintf(pattern, sizeof(pattern), "\"%s\"", key);
    if (pn < 0 || (size_t)pn >= sizeof(pattern)) {
        return NULL;
    }
    const char *at = strstr(line, pattern);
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

static bool json_string(const char *line, const char *key, char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return false;
    }
    out[0] = '\0';
    const char *v = json_value(line, key);
    if (v == NULL || *v != '"') {
        return false;
    }
    v++;
    size_t i = 0;
    while (*v != '\0' && *v != '"') {
        if (*v == '\\') {
            v++;
            if (*v == '\0') {
                break;
            }
        }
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

static bool json_bool(const char *line, const char *key, bool *out) {
    const char *v = json_value(line, key);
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

bool cam_normalize_plate(const char *in, char *out, size_t out_len) {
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
        if (!isalnum(c)) {
            continue;
        }
        if (i + 1 >= out_len) {
            out[i] = '\0';
            return false;
        }
        out[i++] = (char)toupper(c);
    }
    out[i] = '\0';
    return (i > 0);
}

void cam_evaluate(const char *req_id, const char *plate, float confidence, bool has_plate,
                  bool timed_out, cam_outcome_t *out) {
    if (out == NULL) {
        return;
    }
    memset(out, 0, sizeof(*out));
    snprintf(out->req_id, sizeof(out->req_id), "%s", (req_id != NULL) ? req_id : "");
    out->confidence = confidence;

    if (timed_out) {
        out->result = CAM_RESULT_TIMEOUT;
        out->timeout = true;
        snprintf(out->error, sizeof(out->error), "ocr_timeout");
        return;
    }

    if (!has_plate) {
        out->result = CAM_RESULT_NO_PLATE;
        snprintf(out->error, sizeof(out->error), "no_plate_detected");
        return;
    }

    char normalized[CAM_MAX_PLATE];
    if (!cam_normalize_plate(plate, normalized, sizeof(normalized))) {
        out->result = CAM_RESULT_NO_PLATE;
        snprintf(out->error, sizeof(out->error), "no_plate_detected");
        return;
    }

    snprintf(out->plate, sizeof(out->plate), "%s", normalized);

    if (confidence < CAM_MIN_CONFIDENCE) {
        out->result = CAM_RESULT_LOW_CONF;
        snprintf(out->error, sizeof(out->error), "ocr_low_confidence");
        return;
    }

    out->result = CAM_RESULT_OK;
}

size_t cam_build_ocr_result(const cam_outcome_t *outcome, char *out, size_t out_len) {
    if (out == NULL || outcome == NULL || out_len == 0) {
        return 0;
    }
    int n = snprintf(out, out_len,
                     "{\"type\":\"ocr_result\",\"req_id\":\"%s\",\"plate\":\"%s\",\"conf\":%.2f}",
                     outcome->req_id, outcome->plate, (double)outcome->confidence);
    return (n < 0 || (size_t)n >= out_len) ? 0 : (size_t)n;
}

size_t cam_build_ocr_error(const cam_outcome_t *outcome, char *out, size_t out_len) {
    if (out == NULL || outcome == NULL || out_len == 0) {
        return 0;
    }
    int n = snprintf(out, out_len,
                     "{\"type\":\"ocr_error\",\"req_id\":\"%s\",\"error\":\"%s\",\"timeout\":%s}",
                     outcome->req_id, outcome->error, outcome->timeout ? "true" : "false");
    return (n < 0 || (size_t)n >= out_len) ? 0 : (size_t)n;
}

bool cam_parse_capture(const char *line, char *out_req_id, size_t req_id_len, bool *out_flash) {
    if (out_flash != NULL) {
        *out_flash = false;
    }
    if (out_req_id != NULL && req_id_len > 0) {
        out_req_id[0] = '\0';
    }
    if (line == NULL || out_req_id == NULL || req_id_len == 0) {
        return false;
    }

    char type[16];
    if (!json_string(line, "type", type, sizeof(type))) {
        return false;
    }
    if (strcmp(type, "capture") != 0) {
        return false;
    }

    char req_id[CAM_MAX_REQ_ID];
    if (!json_string(line, "req_id", req_id, sizeof(req_id)) || req_id[0] == '\0') {
        return false;
    }
    /* Contract: ^req_[A-Za-z0-9_-]{1,32}$ */
    if (strncmp(req_id, "req_", 4) != 0) {
        return false;
    }
    const char *suffix = req_id + 4;
    size_t suffix_len = strlen(suffix);
    if (suffix_len == 0 || suffix_len > 32) {
        return false;
    }
    for (const char *p = suffix; *p != '\0'; p++) {
        char c = *p;
        bool allowed = (c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
                       (c >= '0' && c <= '9') || c == '_' || c == '-';
        if (!allowed) {
            return false;
        }
    }
    snprintf(out_req_id, req_id_len, "%s", req_id);

    /* `flash` la tuy chon; sai kieu cung khong lam hong yeu cau chup. */
    bool flash = false;
    if (json_bool(line, "flash", &flash) && out_flash != NULL) {
        *out_flash = flash;
    }
    return true;
}
