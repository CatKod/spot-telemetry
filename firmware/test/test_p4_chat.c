/**
 * @file test_p4_chat.c
 * @brief Unit test cho tang chatbot P4 (intent, reply, parse) — host GCC.
 *
 *   node tools/test-firmware.mjs
 */

#include <stdio.h>
#include <string.h>

#include "chatbot_core.h"
#include "chatbot_intent.h"
#include "chatbot_parse.h"
#include "chatbot_reply.h"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, name)                     \
    do {                                      \
        if (cond) {                           \
            g_pass++;                         \
            printf("  ok   %s\n", (name));    \
        } else {                              \
            g_fail++;                         \
            printf("  FAIL %s\n", (name));    \
        }                                     \
    } while (0)

/* ---- Normalize ---------------------------------------------------------- */

static void test_normalize(void) {
    printf("chat_normalize:\n");
    char out[CHAT_MAX_TEXT];

    CHECK(chat_normalize("Còn mấy chỗ trống?", out, sizeof(out)), "chuan hoa cau co dau");
    CHECK(strcmp(out, "con may cho trong") == 0, "bo dau + viet thuong + bo dau cau");

    CHECK(chat_normalize("Xe của tôi ở đâu", out, sizeof(out)), "cau co dau 2");
    CHECK(strcmp(out, "xe cua toi o dau") == 0, "o dau giu nguyen");

    CHECK(chat_normalize("51A-123.45", out, sizeof(out)), "bien so co dau gach va cham");
    CHECK(strcmp(out, "51a12345") == 0, "bo dau gach/cham de trich bien so");

    CHECK(chat_normalize("  nhieu   khoang   trang  ", out, sizeof(out)), "gop khoang trang");
    CHECK(strcmp(out, "nhieu khoang trang") == 0, "cat khoang trang dau/cuoi");

    CHECK(chat_normalize("PHÍ GỬI XE", out, sizeof(out)), "chu hoa co dau");
    CHECK(strcmp(out, "phi gui xe") == 0, "viet thuong");

    CHECK(chat_normalize("Đ", out, sizeof(out)), "D co gach");
    CHECK(strcmp(out, "d") == 0, "D gach -> d");

    CHECK(chat_normalize("", out, sizeof(out)), "chuoi rong");
    CHECK(strcmp(out, "") == 0, "rong -> rong");

    CHECK(chat_normalize(NULL, out, sizeof(out)), "NULL khong crash");
    CHECK(strcmp(out, "") == 0, "NULL -> rong");
}

/* ---- Parse intent ------------------------------------------------------- */

static void expect_intent(const char *text, chat_intent_t want, const char *name) {
    chat_query_t q;
    chat_parse_query(text, &q);
    if (q.intent != want) {
        printf("       (got %s, want %s)\n", chat_intent_name(q.intent),
               chat_intent_name(want));
    }
    CHECK(q.intent == want, name);
}

static void test_intent(void) {
    printf("chat_parse_query (intent):\n");

    expect_intent("Chào bạn", CHAT_INTENT_GREETING, "chao hoi");
    expect_intent("còn mấy chỗ trống?", CHAT_INTENT_FREE_SLOTS, "so cho trong (co dau)");
    expect_intent("con may cho trong", CHAT_INTENT_FREE_SLOTS, "so cho trong (khong dau)");
    expect_intent("bai con trong khong", CHAT_INTENT_FREE_SLOTS, "con trong");
    expect_intent("ô nào đang trống", CHAT_INTENT_SLOT_MAP, "so do o (co dau)");
    expect_intent("cho toi xem so do bai", CHAT_INTENT_SLOT_MAP, "so do bai");
    expect_intent("phí gửi xe bao nhiêu", CHAT_INTENT_FEE, "phi gui xe");
    expect_intent("cong dang mo hay dong", CHAT_INTENT_GATE_STATUS, "trang thai cong");
    expect_intent("mở cổng giúp tôi", CHAT_INTENT_OPEN_GATE, "yeu cau mo cong");
    expect_intent("mo barie di", CHAT_INTENT_OPEN_GATE, "mo barie");
    expect_intent("tạm biệt", CHAT_INTENT_GOODBYE, "tam biet");
    expect_intent("ban lam duoc gi", CHAT_INTENT_HELP, "tro giup");
    expect_intent("hom nay troi dep", CHAT_INTENT_UNKNOWN, "cau ngoai pham vi");

    chat_query_t q;
    chat_parse_query("xe cua toi 51A12345 dau roi", &q);
    CHECK(q.intent == CHAT_INTENT_FIND_CAR, "tim xe + bien so");
    CHECK(strcmp(q.plate, "51A12345") == 0, "bien so 51A12345");

    chat_parse_query("tim xe 51A-123.45 giup toi", &q);
    CHECK(q.intent == CHAT_INTENT_FIND_CAR, "tim xe co dau gach");
    CHECK(strcmp(q.plate, "51A12345") == 0, "bien so sau khi bo dau gach");

    chat_parse_query("xe cua toi 30E12345 o dau", &q);
    CHECK(strcmp(q.plate, "30E12345") == 0, "bien so 30E12345");

    chat_parse_query("xe 1234AB cua toi o dau", &q);
    CHECK(strcmp(q.plate, "1234AB") == 0, "bien so cu 1234AB");

    chat_parse_query("xe cua toi o dau", &q);
    CHECK(q.intent == CHAT_INTENT_UNKNOWN || q.intent == CHAT_INTENT_FIND_CAR,
          "tim xe khong co bien so -> khong crash");
    CHECK(q.plate[0] == '\0', "khong trich duoc bien so tu cau rong");

    chat_parse_query("the 1234 con han khong", &q);
    CHECK(q.intent == CHAT_INTENT_CHECK_CARD, "kiem tra the");
    CHECK(strcmp(q.card, "1234") == 0, "ma the 1234");

    chat_parse_query("the A1B2C3D4 het han chua", &q);
    CHECK(strcmp(q.card, "A1B2C3D4") == 0, "ma the hex");

    chat_parse_query("cong dang mo khong", &q);
    CHECK(q.intent == CHAT_INTENT_GATE_STATUS, "cong (khong phai mo cong)");
}

/* ---- Reply -------------------------------------------------------------- */

static void test_reply_without_ctx(void) {
    printf("chat_build_reply (khong co ctx):\n");
    chat_query_t q;
    chat_reply_t r;

    chat_parse_query("con may cho trong", &q);
    chat_build_reply(&q, NULL, &r);
    CHECK(r.action == CHAT_ACTION_REPLY, "khong co ctx van tra loi");
    CHECK(strstr(r.reply, "chua nhan duoc du lieu") != NULL,
          "noi ro chua co du lieu, khong bia so");

    chat_parse_query("mo cong giup", &q);
    chat_build_reply(&q, NULL, &r);
    CHECK(r.action == CHAT_ACTION_REFUSE, "mo cong -> tu choi");
    CHECK(strstr(r.reply, "khong duoc phep") != NULL, "noi ro khong duoc phep");
}

static void test_reply_with_ctx(void) {
    printf("chat_build_reply (co ctx):\n");
    p4_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.free_slots = 4;
    ctx.occupied[0] = 1;
    ctx.occupied[1] = 2;
    ctx.occupied[2] = 3;
    ctx.occupied[3] = 5;
    ctx.occupied[4] = 6;
    ctx.occupied[5] = 7;
    ctx.occupied_count = 6;
    ctx.gate_open = false;

    chat_query_t q;
    chat_reply_t r;

    chat_parse_query("con may cho trong", &q);
    chat_build_reply(&q, &ctx, &r);
    CHECK(strstr(r.reply, "4/10") != NULL, "so cho trong lay tu ctx");

    chat_parse_query("o nao dang trong", &q);
    chat_build_reply(&q, &ctx, &r);
    CHECK(strstr(r.reply, "1, 2, 3, 5, 6, 7") != NULL, "liet ke o co xe");
    CHECK(strstr(r.reply, "4, 8, 9, 10") != NULL, "liet ke o con trong");

    chat_parse_query("cong dang mo khong", &q);
    chat_build_reply(&q, &ctx, &r);
    CHECK(strstr(r.reply, "DONG") != NULL, "cong dong");

    ctx.gate_open = true;
    chat_build_reply(&q, &ctx, &r);
    CHECK(strstr(r.reply, "MO") != NULL, "cong mo");

    /* Intent can tool */
    chat_parse_query("xe cua toi 51A12345 dau roi", &q);
    chat_build_reply(&q, &ctx, &r);
    CHECK(r.action == CHAT_ACTION_NEED_TOOL, "tim xe -> can tool");
    CHECK(r.tool == P4_TOOL_GET_SESSION, "tool = GET_SESSION");
    CHECK(strcmp(r.arg, "51A12345") == 0, "arg = bien so");

    chat_parse_query("the 1234 con han khong", &q);
    chat_build_reply(&q, &ctx, &r);
    CHECK(r.action == CHAT_ACTION_NEED_TOOL, "kiem the -> can tool");
    CHECK(r.tool == P4_TOOL_CHECK_CARD, "tool = CHECK_CARD");
    CHECK(strcmp(r.arg, "1234") == 0, "arg = ma the");
}

static void test_reply_with_tool(void) {
    printf("chat_build_reply_with_tool:\n");
    chat_query_t q;
    chat_reply_t r;

    chat_parse_query("xe cua toi 51A12345 dau roi", &q);
    chat_build_reply_with_tool(&q, NULL, true, "{\"plate\":\"51A12345\",\"slot_index\":7}", &r);
    CHECK(r.action == CHAT_ACTION_REPLY, "co du lieu -> tra loi");
    CHECK(strstr(r.reply, "vi tri so 7") != NULL, "doc duoc slot_index");
    CHECK(strstr(r.reply, "51A12345") != NULL, "doc duoc plate");

    chat_build_reply_with_tool(&q, NULL, true, "{\"plate\":\"51A12345\",\"slot_index\":7,"
                                              "\"fee_vnd\":15000}",
                               &r);
    CHECK(strstr(r.reply, "15000") != NULL, "co phi khi tool tra ve");

    chat_build_reply_with_tool(&q, NULL, true, "{\"found\":false}", &r);
    CHECK(strstr(r.reply, "Khong tim thay") != NULL, "khong co slot -> noi ro khong tim thay");

    chat_build_reply_with_tool(&q, NULL, false, NULL, &r);
    CHECK(strstr(r.reply, "chua tra cuu duoc") != NULL, "tool loi -> noi ro");

    chat_parse_query("the 1234 con han khong", &q);
    chat_build_reply_with_tool(&q, NULL, true, "{\"active\":true,\"holder\":\"Nguyen Van A\"}",
                               &r);
    CHECK(strstr(r.reply, "con hieu luc") != NULL, "the con han");
    CHECK(strstr(r.reply, "Nguyen Van A") != NULL, "co ten chu the");

    chat_build_reply_with_tool(&q, NULL, true, "{\"active\":false}", &r);
    CHECK(strstr(r.reply, "khong con hieu luc") != NULL, "the het han");

    /* Intent khong can tool van di qua nhanh thuong. */
    chat_parse_query("con may cho trong", &q);
    p4_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.free_slots = 3;
    chat_build_reply_with_tool(&q, &ctx, true, "{}", &r);
    CHECK(strstr(r.reply, "3/10") != NULL, "intent khong can tool van dung ctx");
}

/* ---- Parse frames ------------------------------------------------------- */

static void test_parse_ctx(void) {
    printf("chat_parse_ctx:\n");
    p4_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));

    CHECK(chat_parse_ctx("{\"type\":\"ctx\",\"free\":4,\"occupied\":[1,2,3,5,6,7],"
                         "\"gate\":\"CLOSED\",\"ts\":1702000000}",
                         &ctx),
          "ctx hop le");
    CHECK(ctx.free_slots == 4, "free = 4");
    CHECK(ctx.occupied_count == 6, "6 o co xe");
    CHECK(ctx.occupied[0] == 1 && ctx.occupied[5] == 7, "gia tri o 1..7");
    CHECK(ctx.gate_open == false, "gate CLOSED");

    memset(&ctx, 0, sizeof(ctx));
    CHECK(chat_parse_ctx("{\"type\":\"ctx\",\"free\":0,\"occupied\":[],\"gate\":\"OPEN\"}", &ctx),
          "ctx rong hop le");
    CHECK(ctx.occupied_count == 0, "0 o co xe");
    CHECK(ctx.gate_open == true, "gate OPEN");

    CHECK(!chat_parse_ctx("{\"type\":\"tool_res\",\"free\":4}", &ctx), "sai type -> tu choi");
    CHECK(!chat_parse_ctx("rac", &ctx), "chuoi rac -> tu choi");
    CHECK(!chat_parse_ctx(NULL, &ctx), "NULL -> tu choi");

    /* O ngoai 1..10 phai bi loai, khong lam tran mang. */
    memset(&ctx, 0, sizeof(ctx));
    CHECK(chat_parse_ctx("{\"type\":\"ctx\",\"free\":0,\"occupied\":[0,11,5,\"x\"],"
                         "\"gate\":\"CLOSED\"}",
                         &ctx),
          "occupied co gia tri la");
    CHECK(ctx.occupied_count == 1 && ctx.occupied[0] == 5, "chi giu o 5 (0 va 11 bi loai)");
}

static void test_parse_tool_res(void) {
    printf("chat_parse_tool_res:\n");
    char req_id[P4_MAX_REQ_ID];
    char data[CHAT_MAX_REPLY];
    bool ok = false;

    CHECK(chat_parse_tool_res("{\"type\":\"tool_res\",\"req_id\":\"t_001\",\"ok\":true,"
                              "\"data\":{\"free\":4}}",
                              req_id, sizeof(req_id), &ok, data, sizeof(data)),
          "tool_res hop le");
    CHECK(strcmp(req_id, "t_001") == 0, "req_id doc dung");
    CHECK(ok == true, "ok = true");
    CHECK(strcmp(data, "{\"free\":4}") == 0, "data giu nguyen van JSON");

    CHECK(chat_parse_tool_res("{\"type\":\"tool_res\",\"req_id\":\"t_002\",\"ok\":false,"
                              "\"data\":null}",
                              req_id, sizeof(req_id), &ok, data, sizeof(data)),
          "tool_res data null");
    CHECK(ok == false, "ok = false");
    CHECK(data[0] == '\0', "data null -> rong");

    CHECK(chat_parse_tool_res("{\"type\":\"tool_res\",\"req_id\":\"t_003\",\"ok\":true,"
                              "\"data\":{\"plate\":\"51A12345\","
                              "\"nested\":{\"a\":[1,2,3]}}}",
                              req_id, sizeof(req_id), &ok, data, sizeof(data)),
          "tool_res long nhau");
    CHECK(strstr(data, "\"nested\":{\"a\":[1,2,3]}") != NULL, "giu het JSON long nhau");
    CHECK(data[strlen(data) - 1] == '}', "khong cat cut");

    /* Dau ngoac trong chuoi khong duoc lam lech bo dem. */
    CHECK(chat_parse_tool_res("{\"type\":\"tool_res\",\"req_id\":\"t_004\",\"ok\":true,"
                              "\"data\":{\"note\":\"a } b\"}}",
                              req_id, sizeof(req_id), &ok, data, sizeof(data)),
          "ngoac trong chuoi");
    CHECK(strcmp(data, "{\"note\":\"a } b\"}") == 0, "bo dem ngoac dung");

    CHECK(!chat_parse_tool_res("{\"type\":\"ctx\",\"req_id\":\"t_005\"}", req_id,
                               sizeof(req_id), &ok, data, sizeof(data)),
          "sai type -> tu choi");
    CHECK(!chat_parse_tool_res("{\"type\":\"tool_res\",\"ok\":true}", req_id, sizeof(req_id),
                               &ok, data, sizeof(data)),
          "thieu req_id -> tu choi");
}

int main(void) {
    printf("=== firmware/esp32-p4-chatbot tests ===\n\n");
    test_normalize();
    printf("\n");
    test_intent();
    printf("\n");
    test_reply_without_ctx();
    printf("\n");
    test_reply_with_ctx();
    printf("\n");
    test_reply_with_tool();
    printf("\n");
    test_parse_ctx();
    printf("\n");
    test_parse_tool_res();

    printf("\n=== ket qua: %d pass, %d fail ===\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
