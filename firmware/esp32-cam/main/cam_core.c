/**
 * @file cam_core.c
 * @brief Logic OCR stub cua ESP32-CAM — portable C.
 */

#include "cam_core.h"

#include <ctype.h>
#include <stdio.h>
#include <string.h>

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
