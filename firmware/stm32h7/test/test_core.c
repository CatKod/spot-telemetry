/**
 * @file test_core.c
 * @brief Unit test cho logic portable cua firmware STM32H7.
 *
 * Chay tren host (khong can board):
 *   gcc -std=c11 -Wall -Wextra -I../core test_core.c ../core/parking_core.c \
 *       ../core/uart_ndjson.c -o test_core && ./test_core
 *
 * Hoac dung script: tools/test-firmware.sh
 */

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include "parking_core.h"
#include "uart_ndjson.h"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, name)                                                               \
    do {                                                                                \
        if (cond) {                                                                     \
            g_pass++;                                                                   \
            printf("  ok   %s\n", (name));                                              \
        } else {                                                                        \
            g_fail++;                                                                   \
            printf("  FAIL %s\n", (name));                                              \
        }                                                                               \
    } while (0)

static void test_parking_core(void) {
    printf("parking_core:\n");
    parking_state_t state;
    parking_init(&state);
    CHECK(parking_free_count(&state) == 10, "init -> 10 o trong");
    CHECK(!parking_is_full(&state), "init -> chua full");

    CHECK(parking_update_from_mask(&state, "1010011000"), "mask hop le -> true");
    CHECK(parking_free_count(&state) == 6, "mask 1010011000 -> 6 o trong");
    CHECK(state.occupied[0] == true, "o 1 occupied");
    CHECK(state.occupied[1] == false, "o 2 free");
    CHECK(state.occupied[2] == true, "o 3 occupied");

    char out[12];
    parking_to_mask(&state, out, sizeof(out));
    CHECK(strcmp(out, "1010011000") == 0, "to_mask khop round-trip");

    /* Mask sai do dai -> false, state khong doi. */
    parking_state_t before = state;
    CHECK(!parking_update_from_mask(&state, "101"), "mask ngan -> false");
    CHECK(parking_equal(&state, &before), "state giu nguyen khi mask sai");

    /* Mask ky tu khong hop le -> false. */
    CHECK(!parking_update_from_mask(&state, "101X011000"), "mask ky tu sai -> false");

    /* Full. */
    CHECK(parking_update_from_mask(&state, "1111111111"), "mask full -> true");
    CHECK(parking_free_count(&state) == 0, "full -> 0 o trong");
    CHECK(parking_is_full(&state), "full -> is_full true");

    /* Danh sach o occupied. */
    parking_update_from_mask(&state, "1000100001");
    uint8_t list[10];
    int n = parking_occupied_list(&state, list, 10);
    CHECK(n == 3, "occupied_list co 3 phan tu");
    CHECK(n == 3 && list[0] == 1 && list[1] == 5 && list[2] == 10, "occupied_list dung so o");
}

static void test_ndjson_parse(void) {
    printf("uart_ndjson parse:\n");
    ndjson_frame_t f;

    CHECK(ndjson_parse_line("{\"type\":\"slots\",\"mask\":\"1010011000\",\"free\":6}", &f),
          "parse slots");
    CHECK(f.type == NDJSON_SLOTS, "type = slots");
    CHECK(strcmp(f.mask, "1010011000") == 0, "slots.mask dung");
    CHECK(f.free_count == 6, "slots.free = 6");

    CHECK(ndjson_parse_line("{\"type\":\"rfid\",\"uid\":\"A1B2C3D4\",\"dir\":\"IN\"}", &f),
          "parse rfid");
    CHECK(f.type == NDJSON_RFID, "type = rfid");
    CHECK(strcmp(f.uid, "A1B2C3D4") == 0, "rfid.uid dung");
    CHECK(strcmp(f.dir, "IN") == 0, "rfid.dir = IN");

    CHECK(ndjson_parse_line("{\"type\":\"heartbeat\",\"uptime_sec\":3600,\"err\":null}", &f),
          "parse heartbeat");
    CHECK(f.type == NDJSON_HEARTBEAT, "type = heartbeat");
    CHECK(f.has_uptime && f.uptime_sec == 3600, "uptime_sec = 3600");

    CHECK(ndjson_parse_line("{\"type\":\"cmd\",\"servo\":\"OPEN\",\"tft_msg\":\"WELCOME\","
                            "\"tft_color\":\"GREEN\",\"hold_ms\":5000,\"cmd_id\":\"cmd_0001\"}",
                            &f),
          "parse cmd");
    CHECK(f.type == NDJSON_CMD, "type = cmd");
    CHECK(strcmp(f.servo, "OPEN") == 0, "cmd.servo = OPEN");
    CHECK(strcmp(f.tft_msg, "WELCOME") == 0, "cmd.tft_msg dung");
    CHECK(strcmp(f.tft_color, "GREEN") == 0, "cmd.tft_color = GREEN");
    CHECK(f.has_hold_ms && f.hold_ms == 5000, "cmd.hold_ms = 5000");
    CHECK(strcmp(f.cmd_id, "cmd_0001") == 0, "cmd.cmd_id dung");
    /*
     * `plate` la truong TUY CHON trong frame `cmd` (contract s3-to-h7). Khung
     * cu khong co -> phai parse duoc va `plate` rong, khong duoc coi la loi.
     */
    CHECK(f.plate[0] == '\0', "cmd khong co plate -> rong, khong loi");

    CHECK(ndjson_parse_line("{\"type\":\"cmd\",\"servo\":\"OPEN\",\"plate\":\"51A12345\","
                            "\"tft_msg\":\"XIN CHAO\",\"tft_color\":\"GREEN\",\"hold_ms\":5000}",
                            &f),
          "parse cmd co plate");
    CHECK(f.type == NDJSON_CMD, "type = cmd (co plate)");
    CHECK(strcmp(f.plate, "51A12345") == 0, "cmd.plate dung");
    /* Hai truong doc lap: plate KHONG duoc ghi de tft_msg. */
    CHECK(strcmp(f.tft_msg, "XIN CHAO") == 0, "tft_msg khong bi plate ghi de");

    CHECK(ndjson_parse_line("{\"type\":\"capture\",\"req_id\":\"req_001\",\"flash\":false}", &f),
          "parse capture");
    CHECK(f.type == NDJSON_CAPTURE, "type = capture");
    CHECK(strcmp(f.req_id, "req_001") == 0, "capture.req_id dung");
    CHECK(f.flash == false, "capture.flash = false");

    CHECK(ndjson_parse_line("{\"type\":\"ocr_result\",\"req_id\":\"req_001\",\"plate\":\"51A12345\","
                            "\"conf\":0.91}",
                            &f),
          "parse ocr_result");
    CHECK(f.type == NDJSON_OCR_RESULT, "type = ocr_result");
    CHECK(strcmp(f.plate, "51A12345") == 0, "ocr.plate dung");
    CHECK(f.has_conf && f.conf > 0.90f && f.conf < 0.92f, "ocr.conf ~ 0.91");

    CHECK(ndjson_parse_line("{\"type\":\"ocr_error\",\"req_id\":\"req_001\","
                            "\"error\":\"ocr_timeout\",\"timeout\":true}",
                            &f),
          "parse ocr_error");
    CHECK(f.type == NDJSON_OCR_ERROR, "type = ocr_error");
    CHECK(f.timeout == true, "ocr_error.timeout = true");

    CHECK(ndjson_parse_line("{\"type\":\"ctx\",\"free\":4,\"occupied\":[1,2,3,5,6,7],"
                            "\"gate\":\"CLOSED\",\"ts\":1702000000}",
                            &f),
          "parse ctx");
    CHECK(f.type == NDJSON_CTX, "type = ctx");
    CHECK(f.free_ctx == 4, "ctx.free = 4");
    CHECK(f.occupied_count == 6, "ctx.occupied co 6 phan tu");
    CHECK(f.occupied[0] == 1 && f.occupied[5] == 7, "ctx.occupied dung gia tri");
    CHECK(strcmp(f.gate, "CLOSED") == 0, "ctx.gate = CLOSED");

    /* Frame khong hop le. */
    CHECK(!ndjson_parse_line("not json", &f), "chuoi khong phai JSON -> false");
    CHECK(!ndjson_parse_line("{\"type\":\"unknown_xyz\"}", &f), "type la -> false");
    CHECK(!ndjson_parse_line("", &f), "chuoi rong -> false");
    CHECK(!ndjson_parse_line("{\"mask\":\"1010011000\",\"free\":6}", &f), "thieu type -> false");
    CHECK(!ndjson_parse_line("{\"type\":\"slots\",\"mask\":\"abc\",\"free\":6}", &f),
          "slots thieu mask -> false");
}

static void test_ndjson_build(void) {
    printf("uart_ndjson build:\n");
    char buf[256];

    size_t n = ndjson_build_slots(buf, sizeof(buf), "1010011000", 6);
    CHECK(n > 0, "build_slots tra ve do dai > 0");
    CHECK(strcmp(buf, "{\"type\":\"slots\",\"mask\":\"1010011000\",\"free\":6}") == 0,
          "build_slots dung shape");

    ndjson_frame_t f;
    CHECK(ndjson_parse_line(buf, &f), "build_slots parse lai duoc");

    n = ndjson_build_rfid(buf, sizeof(buf), "A1B2C3D4", "IN");
    CHECK(n > 0 && strstr(buf, "\"uid\":\"A1B2C3D4\"") != NULL, "build_rfid uid");

    n = ndjson_build_heartbeat(buf, sizeof(buf), 3600, NULL);
    CHECK(n > 0 && strstr(buf, "\"err\":null") != NULL, "build_heartbeat err null");

    n = ndjson_build_heartbeat(buf, sizeof(buf), 3600, "uart_timeout");
    CHECK(n > 0 && strstr(buf, "\"err\":\"uart_timeout\"") != NULL, "build_heartbeat err chuoi");

    n = ndjson_build_cmd(buf, sizeof(buf), "OPEN", "WELCOME 51A-12345", "GREEN", true, 5000,
                         "cmd_0001");
    CHECK(n > 0 && strstr(buf, "\"servo\":\"OPEN\"") != NULL, "build_cmd servo");
    CHECK(strstr(buf, "\"hold_ms\":5000") != NULL, "build_cmd hold_ms");
    CHECK(strstr(buf, "\"cmd_id\":\"cmd_0001\"") != NULL, "build_cmd cmd_id");
    CHECK(buf[n - 1] == '}', "build_cmd ket thuc bang }");

    /* Round-trip: build cmd -> parse lai. */
    CHECK(ndjson_parse_line(buf, &f), "build_cmd parse lai duoc");
    CHECK(f.type == NDJSON_CMD && f.hold_ms == 5000, "round-trip cmd giu hold_ms");

    /* Buffer qua nho -> tra 0 (khong ghi tran). */
    char tiny[8];
    CHECK(ndjson_build_slots(tiny, sizeof(tiny), "1010011000", 6) == 0, "buffer nho -> 0");
}

static void test_roundtrip_contract(void) {
    printf("round-trip contract:\n");
    /* Kiem tra chuoi mau trong contracts/uart-protocol/README.md parse dung. */
    const char *samples[] = {
        "{\"type\":\"slots\",\"mask\":\"1010011000\",\"free\":6}",
        "{\"type\":\"rfid\",\"uid\":\"A1B2C3D4\",\"dir\":\"IN\"}",
        "{\"type\":\"heartbeat\",\"uptime_sec\":3600,\"err\":null}",
        "{\"type\":\"cmd\",\"servo\":\"OPEN\",\"tft_msg\":\"WELCOME 51A-12345\","
        "\"tft_color\":\"GREEN\",\"hold_ms\":5000,\"cmd_id\":\"cmd_0001\"}",
        "{\"type\":\"capture\",\"req_id\":\"req_001\",\"flash\":false}",
        "{\"type\":\"ocr_result\",\"req_id\":\"req_001\",\"plate\":\"51A12345\",\"conf\":0.91}",
        "{\"type\":\"ocr_error\",\"req_id\":\"req_001\",\"error\":\"ocr_low_confidence\","
        "\"timeout\":false}",
        "{\"type\":\"ctx\",\"free\":4,\"occupied\":[1,2,3,5,6,7],\"gate\":\"CLOSED\","
        "\"ts\":1702000000}",
        "{\"type\":\"tool_req\",\"tool\":\"GET_SLOTS\",\"arg\":null,\"req_id\":\"t_001\"}",
        "{\"type\":\"tool_res\",\"req_id\":\"t_001\",\"ok\":true,\"data\":{\"free\":4}}",
    };
    int ok = 0;
    for (size_t i = 0; i < sizeof(samples) / sizeof(samples[0]); i++) {
        ndjson_frame_t f;
        if (ndjson_parse_line(samples[i], &f) && f.type != NDJSON_UNKNOWN) {
            ok++;
        } else {
            printf("  FAIL mau khong parse duoc: %s\n", samples[i]);
            g_fail++;
        }
    }
    g_pass += ok;
    printf("  ok   %d/%d mau contract parse duoc\n", ok, (int)(sizeof(samples) / sizeof(samples[0])));
}

int main(void) {
    printf("=== firmware/stm32h7 core tests ===\n\n");
    test_parking_core();
    test_ndjson_parse();
    test_ndjson_build();
    test_roundtrip_contract();

    printf("\n=== ket qua: %d pass, %d fail ===\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
