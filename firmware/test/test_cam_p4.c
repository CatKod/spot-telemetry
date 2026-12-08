/**
 * @file test_cam_p4.c
 * @brief Unit test cho logic portable cua ESP32-CAM va ESP32-P4.
 *
 *   gcc -std=c11 -Wall -Wextra -I../../esp32-cam/core -I../../esp32-p4-chatbot/core \
 *       test_cam_p4.c ../../esp32-cam/core/cam_core.c ../../esp32-p4-chatbot/core/chatbot_core.c \
 *       -o test_cam_p4 && ./test_cam_p4
 */

#include <stdio.h>
#include <string.h>

#include "cam_core.h"
#include "chatbot_core.h"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, name)                  \
    do {                                   \
        if (cond) {                        \
            g_pass++;                      \
            printf("  ok   %s\n", (name)); \
        } else {                           \
            g_fail++;                      \
            printf("  FAIL %s\n", (name)); \
        }                                  \
    } while (0)

static void test_cam_evaluate(void) {
    printf("cam_evaluate:\n");
    cam_outcome_t o;

    cam_evaluate("req_001", "51a-123.45", 0.91f, true, false, &o);
    CHECK(o.result == CAM_RESULT_OK, "OCR tot -> OK");
    CHECK(strcmp(o.plate, "51A12345") == 0, "plate chuan hoa");
    CHECK(strcmp(o.req_id, "req_001") == 0, "req_id echo lai");
    CHECK(o.confidence > 0.90f, "confidence giu lai");

    cam_evaluate("req_002", "51A12345", 0.45f, true, false, &o);
    CHECK(o.result == CAM_RESULT_LOW_CONF, "confidence thap -> LOW_CONF");
    CHECK(strcmp(o.error, "ocr_low_confidence") == 0, "error = ocr_low_confidence");

    cam_evaluate("req_003", "", 0.0f, false, false, &o);
    CHECK(o.result == CAM_RESULT_NO_PLATE, "khong thay bien so -> NO_PLATE");
    CHECK(strcmp(o.error, "no_plate_detected") == 0, "error = no_plate_detected");

    cam_evaluate("req_004", NULL, 0.0f, true, true, &o);
    CHECK(o.result == CAM_RESULT_TIMEOUT, "timeout -> TIMEOUT");
    CHECK(o.timeout == true, "timeout flag = true");
    CHECK(strcmp(o.error, "ocr_timeout") == 0, "error = ocr_timeout");
}

static void test_cam_build(void) {
    printf("cam build frames:\n");
    char buf[256];
    cam_outcome_t o;

    cam_evaluate("req_001", "51A12345", 0.91f, true, false, &o);
    size_t n = cam_build_ocr_result(&o, buf, sizeof(buf));
    CHECK(n > 0, "build_ocr_result tra do dai > 0");
    CHECK(strcmp(buf,
                 "{\"type\":\"ocr_result\",\"req_id\":\"req_001\",\"plate\":\"51A12345\","
                 "\"conf\":0.91}") == 0,
          "ocr_result dung shape contract");

    cam_evaluate("req_002", NULL, 0.0f, false, true, &o);
    n = cam_build_ocr_error(&o, buf, sizeof(buf));
    CHECK(n > 0, "build_ocr_error tra do dai > 0");
    CHECK(strcmp(buf,
                 "{\"type\":\"ocr_error\",\"req_id\":\"req_002\",\"error\":\"ocr_timeout\","
                 "\"timeout\":true}") == 0,
          "ocr_error dung shape contract");
}

static void test_p4_parse_tool_tag(void) {
    printf("p4_parse_tool_tag:\n");
    p4_tool_t tool;
    char arg[P4_MAX_ARG];

    p4_parse_tool_tag("Bai co 4 o trong. [CMD:GET_SLOTS]", &tool, arg, sizeof(arg));
    CHECK(tool == P4_TOOL_GET_SLOTS, "tag GET_SLOTS -> dung tool");
    CHECK(arg[0] == '\0', "GET_SLOTS khong co arg");

    p4_parse_tool_tag("The cua ban [CMD:CHECK_CARD(1234)] het han", &tool, arg, sizeof(arg));
    CHECK(tool == P4_TOOL_CHECK_CARD, "tag CHECK_CARD -> dung tool");
    CHECK(strcmp(arg, "1234") == 0, "arg = 1234");

    p4_parse_tool_tag("[CMD:GET_SESSION]", &tool, arg, sizeof(arg));
    CHECK(tool == P4_TOOL_GET_SESSION, "tag GET_SESSION -> dung tool");

    p4_parse_tool_tag("Xin chao, khong co lenh gi", &tool, arg, sizeof(arg));
    CHECK(tool == P4_TOOL_NONE, "khong co tag -> NONE");

    p4_parse_tool_tag("[CMD:UNKNOWN_TOOL]", &tool, arg, sizeof(arg));
    CHECK(tool == P4_TOOL_NONE, "tool la -> NONE");

    p4_parse_tool_tag("[CMD:GET_SLOTS", &tool, arg, sizeof(arg));
    CHECK(tool == P4_TOOL_NONE, "tag khong dong -> NONE");
}

static void test_p4_prompt(void) {
    printf("p4_build_prompt:\n");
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

    char prompt[P4_MAX_PROMPT];
    size_t n = p4_build_prompt(&ctx, prompt, sizeof(prompt));
    CHECK(n > 0, "build_prompt tra do dai > 0");
    CHECK(strstr(prompt, "4/10") != NULL, "prompt co so o trong");
    CHECK(strstr(prompt, "DONG") != NULL, "prompt co trang thai cong");
    CHECK(strstr(prompt, "1 2 3 5 6 7") != NULL, "prompt co danh sach o occupied");

    ctx.gate_open = true;
    n = p4_build_prompt(&ctx, prompt, sizeof(prompt));
    CHECK(strstr(prompt, "MO") != NULL, "gate open -> MO");
}

static void test_p4_build_frames(void) {
    printf("p4 build frames:\n");
    char buf[256];

    size_t n = p4_build_tool_req(P4_TOOL_GET_SLOTS, NULL, "t_001", buf, sizeof(buf));
    CHECK(n > 0, "build_tool_req tra do dai > 0");
    CHECK(strcmp(buf,
                 "{\"type\":\"tool_req\",\"tool\":\"GET_SLOTS\",\"arg\":null,"
                 "\"req_id\":\"t_001\"}") == 0,
          "tool_req dung shape contract");

    n = p4_build_tool_req(P4_TOOL_CHECK_CARD, "1234", "t_002", buf, sizeof(buf));
    CHECK(n > 0 && strstr(buf, "\"arg\":\"1234\"") != NULL, "tool_req co arg");
    CHECK(strstr(buf, "\"tool\":\"CHECK_CARD\"") != NULL, "tool_req dung tool");

    n = p4_build_tool_res("t_001", true, "{\"free\":4}", buf, sizeof(buf));
    CHECK(n > 0, "build_tool_res tra do dai > 0");
    CHECK(strcmp(buf,
                 "{\"type\":\"tool_res\",\"req_id\":\"t_001\",\"ok\":true,"
                 "\"data\":{\"free\":4}}") == 0,
          "tool_res dung shape contract");

    n = p4_build_tool_res("t_002", false, NULL, buf, sizeof(buf));
    CHECK(n > 0 && strstr(buf, "\"data\":null") != NULL, "tool_res data null");
    CHECK(strstr(buf, "\"ok\":false") != NULL, "tool_res ok=false");
}

static void test_cam_parse_capture(void) {
    printf("cam_parse_capture:\n");
    char req[CAM_MAX_REQ_ID];
    bool flash;

    CHECK(cam_parse_capture("{\"type\":\"capture\",\"req_id\":\"req_001\",\"flash\":true}", req,
                            sizeof(req), &flash),
          "frame capture hop le");
    CHECK(strcmp(req, "req_001") == 0, "req_id doc dung");
    CHECK(flash == true, "flash = true");

    CHECK(cam_parse_capture("{\"type\":\"capture\",\"req_id\":\"req_A-b_9\"}", req, sizeof(req),
                            &flash),
          "req_id co dau - va _ van hop le");
    CHECK(flash == false, "thieu flash -> false");

    CHECK(!cam_parse_capture("{\"type\":\"ocr_result\",\"req_id\":\"req_001\"}", req, sizeof(req),
                             &flash),
          "sai type -> tu choi");
    CHECK(!cam_parse_capture("{\"type\":\"capture\"}", req, sizeof(req), &flash),
          "thieu req_id -> tu choi");
    CHECK(!cam_parse_capture("{\"type\":\"capture\",\"req_id\":\"c1a2b3c4\"}", req, sizeof(req),
                             &flash),
          "req_id sai tien to req_ -> tu choi");
    CHECK(!cam_parse_capture("{\"type\":\"capture\",\"req_id\":\"req_co dau cach\"}", req,
                             sizeof(req), &flash),
          "req_id co ky tu la -> tu choi");
    CHECK(!cam_parse_capture("khong phai json", req, sizeof(req), &flash),
          "chuoi rac -> tu choi");
    CHECK(!cam_parse_capture(NULL, req, sizeof(req), &flash), "NULL -> tu choi");
}

int main(void) {
    printf("=== firmware/esp32-cam + esp32-p4-chatbot core tests ===\n\n");
    test_cam_evaluate();
    test_cam_build();
    test_cam_parse_capture();
    test_p4_parse_tool_tag();
    test_p4_prompt();
    test_p4_build_frames();

    printf("\n=== ket qua: %d pass, %d fail ===\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
