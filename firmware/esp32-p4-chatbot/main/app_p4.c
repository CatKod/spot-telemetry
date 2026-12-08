/**
 * @file app_p4.c
 * @brief Vong lap chatbot P4.
 *
 * Luong mot cau hoi:
 *   1. Nguoi dung go (console / UI) -> `chat_parse_query`.
 *   2. `chat_build_reply` quyet dinh: tra loi ngay, hay can goi tool.
 *   3. Neu can tool: gui `tool_req` sang S3, cho `tool_res` (co timeout), roi
 *      `chat_build_reply_with_tool` render cau tra loi cuoi.
 *   4. Hien cau tra loi len man hinh (hoac console khi chua co LVGL).
 *
 * Context bom tu S3 qua frame `ctx` duoc cap nhat lien tuc trong vong lap.
 * P4 khong bao gio tu goi Supabase — dung theo contracts/uart-protocol.
 */

#include "app_p4.h"

#include <stdio.h>
#include <string.h>

#include "chatbot_console.h"
#include "chatbot_core.h"
#include "chatbot_intent.h"
#include "chatbot_link.h"
#include "chatbot_parse.h"
#include "chatbot_reply.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "port_display.h"
#include "ui_p4.h"

static const char *TAG = "app_p4";

#define APP_LINE_MAX 320
/** Cho `tool_res` toi da 2 s (S3 phai gui lenh Supabase). */
#define TOOL_TIMEOUT_MS 2000

static p4_context_t s_ctx;
static bool s_has_ctx;

static int64_t now_ms(void) { return esp_timer_get_time() / 1000; }

static void show(const char *question, const char *text) {
    /* Man hinh co the khong khoi tao duoc — console van la kenh du phong. */
    ui_p4_add_exchange(question, text);
    p4_display_refresh_now();

    ESP_LOGI(TAG, "TRA LOI: %s", text);
    printf("\n[P4] %s\n> ", text);
    fflush(stdout);
}

/** Nhan cac frame tu S3, cap nhat context. Tra true neu vua nhan `tool_res`. */
static bool drain_link(char *tool_req_id, bool *tool_ok, char *tool_data, size_t data_len) {
    char line[APP_LINE_MAX];
    bool got_tool = false;

    while (chat_link_poll_line(line, sizeof(line))) {
        char type[16];
        /* Doc `type` re: chi can biet la ctx hay tool_res. */
        const char *at = strstr(line, "\"type\":\"");
        if (at == NULL) {
            continue;
        }
        at += 8;
        size_t n = 0;
        while (at[n] != '\0' && at[n] != '"' && n + 1 < sizeof(type)) {
            type[n] = at[n];
            n++;
        }
        type[n] = '\0';

        if (strcmp(type, "ctx") == 0) {
            if (chat_parse_ctx(line, &s_ctx)) {
                s_has_ctx = true;
                ui_p4_update_slots(&s_ctx);
            }
        } else if (strcmp(type, "tool_res") == 0) {
            if (tool_req_id == NULL || tool_ok == NULL || tool_data == NULL) {
                continue; /* caller khong xin tool_res */
            }
            char req_id[P4_MAX_REQ_ID];
            bool ok = false;
            if (chat_parse_tool_res(line, req_id, sizeof(req_id), &ok, tool_data, data_len)) {
                (void)snprintf(tool_req_id, P4_MAX_REQ_ID, "%s", req_id);
                *tool_ok = ok;
                got_tool = true;
            }
        } else if (strcmp(type, "tool_req") == 0) {
            /* P4 la ben gui tool_req; nhan lai la bat thuong. */
            ESP_LOGW(TAG, "nhan tool_req tu S3 (khong mong doi)");
        }
    }
    return got_tool;
}

static void handle_question(const char *text) {
    chat_query_t query;
    chat_parse_query(text, &query);

    chat_reply_t reply;
    chat_build_reply(&query, s_has_ctx ? &s_ctx : NULL, &reply);

    if (reply.action == CHAT_ACTION_REPLY || reply.action == CHAT_ACTION_REFUSE) {
        show(text, reply.reply);
        return;
    }

    /* action == NEED_TOOL */
    char req_id[P4_MAX_REQ_ID];
    chat_link_next_req_id(req_id, sizeof(req_id));
    if (!chat_link_send_tool_req(reply.tool, reply.arg, req_id)) {
        show(text, "Toi khong gui duoc yeu cau toi bo dieu khien. Ban thu lai sau.");
        return;
    }

    char tool_data[CHAT_MAX_REPLY];
    tool_data[0] = '\0';
    char got_id[P4_MAX_REQ_ID];
    got_id[0] = '\0';
    bool got_ok = false;
    bool got = false;

    const int64_t deadline = now_ms() + TOOL_TIMEOUT_MS;
    while (now_ms() < deadline) {
        if (drain_link(got_id, &got_ok, tool_data, sizeof(tool_data))) {
            got = (strcmp(got_id, req_id) == 0);
            if (got) {
                break;
            }
            /* tool_res cua yeu cau khac: bo qua va cho tiep. */
        }
        vTaskDelay(pdMS_TO_TICKS(10));
    }

    if (!got) {
        show(text, "Bo dieu khien khong tra loi kip. Ban thu lai sau it giay.");
        return;
    }

    chat_build_reply_with_tool(&query, s_has_ctx ? &s_ctx : NULL, got_ok, tool_data, &reply);
    show(text, reply.reply);
}

void app_p4_run(void) {
    memset(&s_ctx, 0, sizeof(s_ctx));
    s_has_ctx = false;

    printf("\n=== Tro ly bai do xe ===\n");
    printf("Hoi: con may cho trong / o nao dang trong / xe cua toi o dau / phi gui xe\n> ");
    fflush(stdout);

    char question[CHAT_MAX_TEXT];
    for (;;) {
        /* Cap nhat context ke ca khi khong co cau hoi. */
        (void)drain_link(NULL, NULL, NULL, 0);

        if (!chat_console_poll(question, sizeof(question))) {
            vTaskDelay(pdMS_TO_TICKS(20));
            continue;
        }
        if (question[0] == '\0') {
            continue;
        }
        handle_question(question);
    }
}
