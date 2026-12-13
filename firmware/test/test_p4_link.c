/**
 * @file test_p4_link.c
 * @brief Test host cho `p4_ctx_link.c` — luat parse `ctx`/`tool_res` va
 *        serialize `tool_req` theo `contracts/uart-protocol/s3-p4.schema.json`.
 *
 * Chay bang `node tools/test-firmware.mjs` (suite `esp32_p4_link`).
 *
 * Vi sao test o day chu khong phai tren board: mot loi parse chi lo ra khi S3
 * gui dung cai frame do, va tren board thi phai nap firmware, cam day, bat
 * board kia. O day frame that trong contract duoc dua vao nguyen van.
 */
#include <stdio.h>
#include <string.h>

#include "p4_ctx_link.h"

static int g_fail;
static int g_pass;

#define CHECK(cond, msg)                                            \
    do {                                                            \
        if (cond) {                                                 \
            g_pass++;                                               \
        } else {                                                    \
            g_fail++;                                               \
            printf("  [FAIL] %s (line %d)\n", msg, __LINE__);       \
        }                                                           \
    } while (0)

/* --------------------------------------------------------------- ctx */

static void test_ctx_full(void) {
    const char *line =
        "{\"type\":\"ctx\",\"free\":4,\"occupied\":[1,2,3,5,6,7],\"gate\":\"CLOSED\","
        "\"ts\":1702000000}";
    p4_link_msg_t m;

    printf("ctx day du (frame nguyen van tu contract README):\n");
    CHECK(p4_link_parse(line, &m), "parse duoc");
    CHECK(m.type == P4_LINK_MSG_CTX, "type la CTX");
    CHECK(m.ctx.valid, "valid=true");
    CHECK(m.ctx.free_count == 4, "free=4");
    CHECK(m.ctx.occupied_count == 6, "occupied co 6 phan tu");
    CHECK(m.ctx.occupied[0] == 1, "o dau la 1");
    CHECK(m.ctx.occupied[5] == 7, "o cuoi la 7");
    CHECK(!m.ctx.gate_open, "gate CLOSED -> gate_open=false");
    CHECK(m.ctx.ts == 1702000000L, "ts doc duoc");
}

static void test_ctx_gate_open(void) {
    const char *line = "{\"type\":\"ctx\",\"free\":10,\"occupied\":[],\"gate\":\"OPEN\"}";
    p4_link_msg_t m;

    printf("ctx bai trong, cong mo:\n");
    CHECK(p4_link_parse(line, &m), "parse duoc");
    CHECK(m.ctx.free_count == 10, "free=10");
    CHECK(m.ctx.occupied_count == 0, "occupied rong");
    CHECK(m.ctx.gate_open, "gate OPEN");
    CHECK(m.ctx.ts == 0, "khong co ts -> 0, khong phai gia tri rac");
}

static void test_ctx_recent_in(void) {
    const char *line =
        "{\"type\":\"ctx\",\"free\":5,\"occupied\":[2,4],\"gate\":\"CLOSED\","
        "\"recent_in\":[{\"plate\":\"30M4253\",\"time_in\":\"10:01\"},"
        "{\"plate\":\"29A60225\",\"time_in\":\"10:04\"}]}";
    p4_link_msg_t m;

    printf("ctx co recent_in (lay xe vao gan nhat):\n");
    CHECK(p4_link_parse(line, &m), "parse duoc");
    CHECK(m.ctx.recent_count == 2, "dem duoc 2 lan vao");
    CHECK(strcmp(m.ctx.recent_plate, "29A60225") == 0, "lay bien so cua lan MOI NHAT");
}

static void test_ctx_out_of_range_slot(void) {
    /* Contract ghi 1..10; mot phan tu 0 hoac 11 la S3 gui loi. Bo phan tu do,
     * giu 3 o con lai — hong mot o khong duoc lam mat ca trang thai bai. */
    const char *line =
        "{\"type\":\"ctx\",\"free\":7,\"occupied\":[0,3,11,4,10],\"gate\":\"CLOSED\"}";
    p4_link_msg_t m;

    printf("ctx co o ngoai 1..10 bi bo qua:\n");
    CHECK(p4_link_parse(line, &m), "parse duoc");
    CHECK(m.ctx.occupied_count == 3, "chi giu 3, 4, 10");
    CHECK(m.ctx.occupied[0] == 3 && m.ctx.occupied[1] == 4 && m.ctx.occupied[2] == 10,
          "dung 3 o hop le theo thu tu");
}

static void test_ctx_missing_required(void) {
    p4_link_msg_t m;

    printf("ctx thieu truong bat buoc:\n");
    /* `free` va `gate` nam trong `required` cua schema. */
    CHECK(!p4_link_parse("{\"type\":\"ctx\",\"occupied\":[],\"gate\":\"OPEN\"}", &m),
          "thieu free -> tu choi");
    CHECK(!p4_link_parse("{\"type\":\"ctx\",\"free\":3,\"occupied\":[]}", &m),
          "thieu gate -> tu choi");
}

static void test_ctx_free_out_of_range(void) {
    /* `free` ngoai 0..10: clamp thay vi tu choi. Frame van mang occupied dung,
     * nen bo ca frame vi mot truong so sai la mat du lieu that. */
    p4_link_msg_t m;

    printf("ctx free ngoai 0..10 duoc clamp:\n");
    CHECK(p4_link_parse("{\"type\":\"ctx\",\"free\":99,\"occupied\":[],\"gate\":\"CLOSED\"}", &m),
          "parse duoc");
    CHECK(m.ctx.free_count == 10, "clamp ve 10");
}

/* ---------------------------------------------------------- tool_res */

static void test_tool_res_ok(void) {
    const char *line =
        "{\"type\":\"tool_res\",\"req_id\":\"t_0007\",\"ok\":true,\"data\":{\"free\":4}}";
    p4_link_msg_t m;

    printf("tool_res thanh cong:\n");
    CHECK(p4_link_parse(line, &m), "parse duoc");
    CHECK(m.type == P4_LINK_MSG_TOOL_RES, "type la TOOL_RES");
    CHECK(strcmp(m.req_id, "t_0007") == 0, "req_id echo dung");
    CHECK(m.ok, "ok=true");
    CHECK(m.has_data_free && m.data_free == 4, "data.free=4");
}

static void test_tool_res_fail(void) {
    const char *line =
        "{\"type\":\"tool_res\",\"req_id\":\"t_0008\",\"ok\":false,"
        "\"data\":{\"reason\":\"not_implemented\"}}";
    p4_link_msg_t m;

    printf("tool_res that bai co ly do:\n");
    CHECK(p4_link_parse(line, &m), "parse duoc");
    CHECK(!m.ok, "ok=false");
    CHECK(!m.has_data_free, "khong co data.free");
    CHECK(strcmp(m.reason, "not_implemented") == 0, "doc duoc reason");
}

static void test_tool_res_nested_free_not_confused(void) {
    /* `free` nam trong `data`, khong phai cap goc. Neu parser tim key tren ca
     * dong thi mot `free` o cap goc (khac contract, nhung co the xay ra) se bi
     * nham. Kiem tra bang cach gui CA HAI. */
    const char *line =
        "{\"type\":\"tool_res\",\"req_id\":\"t_0009\",\"ok\":true,\"free\":99,"
        "\"data\":{\"free\":4}}";
    p4_link_msg_t m;

    printf("tool_res: data.free khong bi nham voi free cap goc:\n");
    CHECK(p4_link_parse(line, &m), "parse duoc");
    CHECK(m.has_data_free && m.data_free == 4, "lay data.free=4, khong phai 99");
}

static void test_tool_res_missing_req_id(void) {
    p4_link_msg_t m;

    printf("tool_res thieu req_id:\n");
    CHECK(!p4_link_parse("{\"type\":\"tool_res\",\"ok\":true}", &m),
          "req_id trong required -> tu choi");
}

/* ---------------------------------------------------------- serialize */

static void test_build_tool_req(void) {
    char buf[P4_LINK_LINE_MAX];
    size_t n;

    printf("tool_req serialize:\n");
    n = p4_link_build_tool_req(buf, sizeof(buf), "GET_SLOTS", NULL, "t_0001");
    CHECK(n > 0, "tao duoc");
    CHECK(strcmp(buf,
                 "{\"type\":\"tool_req\",\"tool\":\"GET_SLOTS\",\"arg\":null,"
                 "\"req_id\":\"t_0001\"}") == 0,
          "GET_SLOTS khong arg -> arg:null");

    n = p4_link_build_tool_req(buf, sizeof(buf), "CHECK_CARD", "1234", "t_0002");
    CHECK(n > 0, "tao duoc");
    CHECK(strstr(buf, "\"arg\":\"1234\"") != NULL, "CHECK_CARD co arg chuoi");

    n = p4_link_build_tool_req(buf, sizeof(buf), "GET_SESSION", "30M4253", "t_0003");
    CHECK(n > 0, "tao duoc");
    CHECK(strstr(buf, "\"tool\":\"GET_SESSION\"") != NULL, "GET_SESSION hop le");
}

static void test_build_tool_req_rejects(void) {
    char buf[P4_LINK_LINE_MAX];

    printf("tool_req tu choi input sai:\n");
    /* Ten ngoai enum cua contract: S3 se tra unknown_tool, nen khong gui. */
    CHECK(p4_link_build_tool_req(buf, sizeof(buf), "OPEN_GATE", NULL, "t_0004") == 0,
          "tool ngoai enum -> 0");
    CHECK(p4_link_build_tool_req(buf, sizeof(buf), "GET_SLOTS", NULL, "") == 0,
          "req_id rong -> 0");
    CHECK(p4_link_build_tool_req(buf, 8, "GET_SLOTS", NULL, "t_0005") == 0,
          "buffer qua nho -> 0, khong cat ra frame hong");
    CHECK(p4_link_tool_valid("GET_SLOTS"), "GET_SLOTS hop le");
    CHECK(!p4_link_tool_valid("get_slots"), "ten sai hoa thuong -> khong hop le");
    CHECK(!p4_link_tool_valid(NULL), "NULL -> khong hop le");
}

/* ------------------------------------------------------- line framing */

static void test_take_line(void) {
    char   buf[128];
    char   out[P4_LINK_LINE_MAX];
    size_t len;

    printf("take_line tach dong tu bo dem byte tho:\n");

    /* Hai frame den cung mot lan doc: phai lay duoc ca hai, theo thu tu. */
    strcpy(buf, "{\"a\":1}\n{\"b\":2}\n");
    len = strlen(buf);
    CHECK(p4_link_take_line(buf, &len, out, sizeof(out)), "lay dong 1");
    CHECK(strcmp(out, "{\"a\":1}") == 0, "dong 1 dung");
    CHECK(p4_link_take_line(buf, &len, out, sizeof(out)), "lay dong 2");
    CHECK(strcmp(out, "{\"b\":2}") == 0, "dong 2 dung");
    CHECK(!p4_link_take_line(buf, &len, out, sizeof(out)), "het dong -> false");
    CHECK(len == 0, "bo dem rong");

    /* Dong chua hoan chinh (chua co '\n') phai doi, khong duoc cat ra. */
    strcpy(buf, "{\"partial\":");
    len = strlen(buf);
    CHECK(!p4_link_take_line(buf, &len, out, sizeof(out)), "chua co newline -> doi");
    CHECK(len == 11, "bo dem giu nguyen");

    /* `\r\n` tu terminal: `\r` bi cat, frame van parse duoc. */
    strcpy(buf, "{\"type\":\"ctx\",\"free\":1,\"occupied\":[],\"gate\":\"OPEN\"}\r\n");
    len = strlen(buf);
    CHECK(p4_link_take_line(buf, &len, out, sizeof(out)), "lay duoc");
    CHECK(out[strlen(out) - 1] == '}', "khong con \\r o cuoi");
    {
        p4_link_msg_t m;
        CHECK(p4_link_parse(out, &m) && m.ctx.free_count == 1, "frame sau khi cat van parse duoc");
    }
}

/* --------------------------------------------------------------- khac */

static void test_ignores_other_directions(void) {
    p4_link_msg_t m;

    printf("bo qua frame khong phai S3->P4:\n");
    CHECK(!p4_link_parse("{\"type\":\"tool_req\",\"tool\":\"GET_SLOTS\",\"req_id\":\"x\"}", &m),
          "tool_req la chieu P4->S3, khong nhan");
    CHECK(!p4_link_parse("{\"type\":\"slots\",\"mask\":\"1010101010\",\"free\":5}", &m),
          "slots la frame H7->S3, khong nhan");
    CHECK(!p4_link_parse("khong phai json", &m), "chuoi thuong -> false");
    CHECK(!p4_link_parse("", &m), "chuoi rong -> false");
    CHECK(!p4_link_parse(NULL, &m), "NULL -> false");
    CHECK(m.type == P4_LINK_MSG_NONE, "type = NONE khi khong nhan");
}

static void test_roundtrip_ctx_then_tool(void) {
    /* Mo phong mot luot thuc: S3 day ctx, P4 hoi tool, S3 tra loi khop. */
    p4_ctx_t      ctx;
    p4_link_msg_t m;
    char          req[P4_LINK_LINE_MAX];
    size_t        n;

    printf("luot day du: ctx -> tool_req -> tool_res:\n");
    CHECK(p4_link_parse("{\"type\":\"ctx\",\"free\":6,\"occupied\":[4,7,8,9],"
                        "\"gate\":\"OPEN\"}",
                        &m),
          "nhan ctx");
    ctx = m.ctx;
    CHECK(ctx.free_count == 6, "free=6");

    n = p4_link_build_tool_req(req, sizeof(req), "GET_SLOTS", NULL, "t_0042");
    CHECK(n > 0, "tao tool_req");

    CHECK(p4_link_parse("{\"type\":\"tool_res\",\"req_id\":\"t_0042\",\"ok\":true,"
                        "\"data\":{\"mask\":\"1011001110\",\"free\":6}}",
                        &m),
          "nhan tool_res");
    CHECK(strcmp(m.req_id, "t_0042") == 0, "khop req_id");
    CHECK(m.ok && m.data_free == 6, "so lieu thong nhat voi ctx");
}

int main(void) {
    printf("=== test_p4_link (s3-p4 contract, host build) ===\n");
    test_ctx_full();
    test_ctx_gate_open();
    test_ctx_recent_in();
    test_ctx_out_of_range_slot();
    test_ctx_missing_required();
    test_ctx_free_out_of_range();
    test_tool_res_ok();
    test_tool_res_fail();
    test_tool_res_nested_free_not_confused();
    test_tool_res_missing_req_id();
    test_build_tool_req();
    test_build_tool_req_rejects();
    test_take_line();
    test_ignores_other_directions();
    test_roundtrip_ctx_then_tool();

    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    if (g_fail != 0) {
        printf("[FAIL] test_p4_link co test that bai\n");
        return 1;
    }
    printf("[OK] test_p4_link pass het\n");
    return 0;
}
