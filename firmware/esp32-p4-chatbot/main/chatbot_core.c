/**
 * @file chatbot_core.c
 * @brief Logic chatbot ESP32-P4 — portable C.
 */

#include "chatbot_core.h"

#include <stdio.h>
#include <string.h>

p4_tool_t p4_tool_from_name(const char *name) {
    if (name == NULL) {
        return P4_TOOL_NONE;
    }
    if (strcmp(name, "GET_SLOTS") == 0) {
        return P4_TOOL_GET_SLOTS;
    }
    if (strcmp(name, "CHECK_CARD") == 0) {
        return P4_TOOL_CHECK_CARD;
    }
    if (strcmp(name, "GET_SESSION") == 0) {
        return P4_TOOL_GET_SESSION;
    }
    return P4_TOOL_NONE;
}

void p4_parse_tool_tag(const char *response, p4_tool_t *out_tool, char *out_arg,
                       size_t out_arg_len) {
    if (out_tool != NULL) {
        *out_tool = P4_TOOL_NONE;
    }
    if (out_arg != NULL && out_arg_len > 0) {
        out_arg[0] = '\0';
    }
    if (response == NULL) {
        return;
    }

    const char *start = strstr(response, "[CMD:");
    if (start == NULL) {
        return;
    }
    start += 5; /* qua "[CMD:" */

    const char *end = strchr(start, ']');
    if (end == NULL) {
        return;
    }

    /* Có thể co dang [CMD:CHECK_CARD(1234)]. */
    char tool_name[P4_MAX_TOOL];
    const char *arg_start = NULL;
    size_t name_len = (size_t)(end - start);

    const char *paren = memchr(start, '(', name_len);
    if (paren != NULL) {
        name_len = (size_t)(paren - start);
        arg_start = paren + 1;
    }

    if (name_len >= sizeof(tool_name)) {
        name_len = sizeof(tool_name) - 1;
    }
    memcpy(tool_name, start, name_len);
    tool_name[name_len] = '\0';

    p4_tool_t tool = p4_tool_from_name(tool_name);
    if (out_tool != NULL) {
        *out_tool = tool;
    }
    if (tool == P4_TOOL_NONE) {
        return;
    }

    if (arg_start != NULL && out_arg != NULL && out_arg_len > 0) {
        const char *arg_end = memchr(arg_start, ')', (size_t)(end - arg_start));
        size_t arg_len = (arg_end != NULL) ? (size_t)(arg_end - arg_start)
                                           : (size_t)(end - arg_start);
        if (arg_len >= out_arg_len) {
            arg_len = out_arg_len - 1;
        }
        memcpy(out_arg, arg_start, arg_len);
        out_arg[arg_len] = '\0';
    }
}

size_t p4_build_prompt(const p4_context_t *ctx, char *prompt, size_t len) {
    if (prompt == NULL || len == 0) {
        return 0;
    }
    if (ctx == NULL) {
        int n = snprintf(prompt, len, "Khong co du lieu bai do.");
        return (n < 0 || (size_t)n >= len) ? 0 : (size_t)n;
    }

    int n = snprintf(prompt, len,
                     "BAI DO XE: %d/10 o trong. Cong dang %s. O dang co xe:", ctx->free_slots,
                     ctx->gate_open ? "MO" : "DONG");
    if (n < 0 || (size_t)n >= len) {
        return 0;
    }
    size_t written = (size_t)n;

    for (int i = 0; i < ctx->occupied_count; i++) {
        int m = snprintf(prompt + written, len - written, " %u", (unsigned)ctx->occupied[i]);
        if (m < 0 || (size_t)m >= len - written) {
            return 0;
        }
        written += (size_t)m;
    }

    if (ctx->recent_in_count > 0) {
        int m = snprintf(prompt + written, len - written, ". Xe vua vao:");
        if (m < 0 || (size_t)m >= len - written) {
            return 0;
        }
        written += (size_t)m;
        for (int i = 0; i < ctx->recent_in_count; i++) {
            int k = snprintf(prompt + written, len - written, " %s", ctx->recent_in[i]);
            if (k < 0 || (size_t)k >= len - written) {
                return 0;
            }
            written += (size_t)k;
        }
    }

    int m = snprintf(prompt + written, len - written, ".");
    if (m < 0 || (size_t)m >= len - written) {
        return 0;
    }
    written += (size_t)m;
    return written;
}

size_t p4_build_tool_req(p4_tool_t tool, const char *arg, const char *req_id, char *out,
                         size_t out_len) {
    if (out == NULL || out_len == 0 || tool == P4_TOOL_NONE) {
        return 0;
    }
    const char *tool_name;
    switch (tool) {
        case P4_TOOL_GET_SLOTS:
            tool_name = "GET_SLOTS";
            break;
        case P4_TOOL_CHECK_CARD:
            tool_name = "CHECK_CARD";
            break;
        case P4_TOOL_GET_SESSION:
            tool_name = "GET_SESSION";
            break;
        default:
            return 0;
    }

    if (arg != NULL && arg[0] != '\0') {
        int n = snprintf(out, out_len,
                         "{\"type\":\"tool_req\",\"tool\":\"%s\",\"arg\":\"%s\",\"req_id\":\"%s\"}",
                         tool_name, arg, (req_id != NULL) ? req_id : "");
        return (n < 0 || (size_t)n >= out_len) ? 0 : (size_t)n;
    }

    int n = snprintf(out, out_len,
                     "{\"type\":\"tool_req\",\"tool\":\"%s\",\"arg\":null,\"req_id\":\"%s\"}",
                     tool_name, (req_id != NULL) ? req_id : "");
    return (n < 0 || (size_t)n >= out_len) ? 0 : (size_t)n;
}

size_t p4_build_tool_res(const char *req_id, bool ok, const char *data_json, char *out,
                         size_t out_len) {
    if (out == NULL || out_len == 0) {
        return 0;
    }
    if (data_json != NULL && data_json[0] != '\0') {
        int n = snprintf(out, out_len,
                         "{\"type\":\"tool_res\",\"req_id\":\"%s\",\"ok\":%s,\"data\":%s}",
                         (req_id != NULL) ? req_id : "", ok ? "true" : "false", data_json);
        return (n < 0 || (size_t)n >= out_len) ? 0 : (size_t)n;
    }
    int n = snprintf(out, out_len,
                     "{\"type\":\"tool_res\",\"req_id\":\"%s\",\"ok\":%s,\"data\":null}",
                     (req_id != NULL) ? req_id : "", ok ? "true" : "false");
    return (n < 0 || (size_t)n >= out_len) ? 0 : (size_t)n;
}
