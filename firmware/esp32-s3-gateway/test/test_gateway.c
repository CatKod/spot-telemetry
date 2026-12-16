/**
 * @file test_gateway.c
 * @brief Unit test cho logic portable cua ESP32-S3 Gateway.
 *
 * Chay tren host:
 *   gcc -std=c11 -Wall -Wextra -I../core test_gateway.c ../core/gateway_core.c \
 *       ../core/uart_ndjson.c ../core/parking_core.c -o test_gateway && ./test_gateway
 */

#include <stdio.h>
#include <string.h>

#include "gateway_core.h"
#include "parking_core.h"
#include "uart_ndjson.h"

static int g_pass = 0;
static int g_fail = 0;

#define CHECK(cond, name)                          \
    do {                                           \
        if (cond) {                                \
            g_pass++;                              \
            printf("  ok   %s\n", (name));         \
        } else {                                   \
            g_fail++;                              \
            printf("  FAIL %s\n", (name));         \
        }                                          \
    } while (0)

static gw_context_t base_ctx(void) {
    gw_context_t ctx;
    memset(&ctx, 0, sizeof(ctx));
    ctx.free_slots = 7;
    ctx.card_known = true;
    ctx.card_is_master = false;
    ctx.card_is_active = true;
    ctx.session_plate[0] = '\0';
    ctx.ocr_plate[0] = '\0';
    ctx.ocr_confidence = 0.95f;
    ctx.admin_override = false;
    return ctx;
}

static void test_normalize_plate(void) {
    printf("gw_normalize_plate:\n");
    char out[GW_MAX_PLATE];

    CHECK(gw_normalize_plate("51a-123.45", out, sizeof(out)) && strcmp(out, "51A12345") == 0,
          "chuan hoa 51a-123.45 -> 51A12345");
    CHECK(gw_normalize_plate(" 51A 12345 ", out, sizeof(out)) && strcmp(out, "51A12345") == 0,
          "chuan hoa bo khoang trang");
    CHECK(!gw_normalize_plate("!!!", out, sizeof(out)), "chuoi ky tu dac biet -> false");
    CHECK(!gw_normalize_plate("", out, sizeof(out)), "chuoi rong -> false");
    CHECK(!gw_normalize_plate(NULL, out, sizeof(out)), "NULL -> false");
}

static void test_levenshtein(void) {
    printf("gw_levenshtein:\n");
    CHECK(gw_levenshtein("", "") == 0, "rong vs rong = 0");
    CHECK(gw_levenshtein("abc", "abc") == 0, "bang nhau = 0");
    CHECK(gw_levenshtein("abc", "abd") == 1, "1 ky tu = 1");
    CHECK(gw_levenshtein("abc", "") == 3, "het 1 chuoi = do dai");
    CHECK(gw_levenshtein("kitten", "sitting") == 3, "kitten/sitting = 3");
}

static void test_fuzzy_match(void) {
    printf("gw_plate_fuzzy_match:\n");
    CHECK(gw_plate_fuzzy_match("51A12345", "51AB2345", 1), "sai 1 ky tu -> khop");
    CHECK(gw_plate_fuzzy_match("51A12345", "51A1234O", 1), "0 vs O -> khop");
    CHECK(gw_plate_fuzzy_match("51a-12345", "51A12345", 1), "chuan hoa truoc -> khop");
    CHECK(!gw_plate_fuzzy_match("51A12345", "51B12456", 1), "sai 2 ky tu -> khong khop");
    CHECK(!gw_plate_fuzzy_match("", "51A12345", 1), "rong -> khong khop");
}

static void test_decide_in(void) {
    printf("gw_decide chuyen IN:\n");
    gw_decision_t d;

    /* Binh thuong: co OCR, bay con trong -> mo. */
    gw_context_t ctx = base_ctx();
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "51A12345");
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(d.open == true, "IN binh thuong -> mo cong");
    CHECK(d.action == GW_ACTION_OPENED_AUTO, "action = OPENED_AUTO");
    CHECK(d.gate == GW_GATE_OPEN, "gate = OPEN");
    CHECK(d.needs_review == false, "khong can review");
    CHECK(strcmp(d.plate, "51A12345") == 0, "plate chuan hoa giu lai");

    /* Bai day -> khong mo. */
    ctx = base_ctx();
    ctx.free_slots = 0;
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "51A12345");
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(d.open == false, "IN khi full -> khong mo");
    CHECK(d.action == GW_ACTION_DENIED_FULL, "action = DENIED_FULL");
    CHECK(d.gate == GW_GATE_CLOSED, "gate = CLOSED");

    /* Khong co OCR -> fallback RFID, van mo nhung can review. */
    ctx = base_ctx();
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(d.open == true, "IN khong OCR -> van mo (fallback RFID)");
    CHECK(d.needs_review == true, "IN khong OCR -> can review");
    CHECK(strcmp(d.tft_color, "YELLOW") == 0, "mau TFT = YELLOW");

    /* OCR do tin cay thap -> van mo nhung can review. */
    ctx = base_ctx();
    ctx.ocr_confidence = 0.5f;
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "51A12345");
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(d.open == true, "OCR conf thap -> van mo");
    CHECK(d.needs_review == true, "OCR conf thap -> can review");

    /* The Master -> luon mo, ke ca khi full. */
    ctx = base_ctx();
    ctx.free_slots = 0;
    ctx.card_is_master = true;
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(d.open == true, "Master khi full -> van mo");
    CHECK(d.action == GW_ACTION_OPENED_ADMIN, "Master -> OPENED_ADMIN");

    /* The khong ton tai -> tu choi. */
    ctx = base_ctx();
    ctx.card_known = false;
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(d.open == false, "the la -> khong mo");
    CHECK(d.needs_review == true, "the la -> can admin xu ly");

    /* The bi vo hieu hoa -> tu choi. */
    ctx = base_ctx();
    ctx.card_is_active = false;
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(d.open == false, "the vo hieu hoa -> khong mo");
}

static void test_decide_out(void) {
    printf("gw_decide chuyen OUT:\n");
    gw_decision_t d;

    /* Bien so khop -> mo. */
    gw_context_t ctx = base_ctx();
    snprintf(ctx.session_plate, sizeof(ctx.session_plate), "51A12345");
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "51A12345");
    gw_decide(GW_DIR_OUT, &ctx, &d);
    CHECK(d.open == true, "OUT khop bien so -> mo");
    CHECK(d.action == GW_ACTION_OPENED_AUTO, "OUT khop -> OPENED_AUTO");
    CHECK(d.needs_review == false, "OUT khop -> khong review");

    /* Sai 1 ky tu -> van mo (fuzzy <= 1). */
    ctx = base_ctx();
    snprintf(ctx.session_plate, sizeof(ctx.session_plate), "51A12345");
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "51AB2345");
    gw_decide(GW_DIR_OUT, &ctx, &d);
    CHECK(d.open == true, "OUT sai 1 ky tu -> van mo");

    /* Sai nhieu ky tu -> khong mo, can admin. */
    ctx = base_ctx();
    snprintf(ctx.session_plate, sizeof(ctx.session_plate), "51A12345");
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "99Z99999");
    gw_decide(GW_DIR_OUT, &ctx, &d);
    CHECK(d.open == false, "OUT lech > 1 ky tu -> khong mo");
    CHECK(d.action == GW_ACTION_DENIED_MISMATCH, "action = DENIED_MISMATCH");
    CHECK(d.needs_review == true, "OUT lech -> can review");

    /* Admin override -> luon mo. */
    ctx = base_ctx();
    ctx.admin_override = true;
    snprintf(ctx.session_plate, sizeof(ctx.session_plate), "51A12345");
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "99Z99999");
    gw_decide(GW_DIR_OUT, &ctx, &d);
    CHECK(d.open == true, "admin override -> mo");
    CHECK(d.action == GW_ACTION_OPENED_ADMIN, "override -> OPENED_ADMIN");
}

static void test_plate_reaches_every_branch(void) {
    printf("plate co mat o moi nhanh return:\n");
    gw_decision_t d;

    /*
     * Truoc day khoi chuan hoa bien so nam SAU cac nhanh admin/master/vo-hieu,
     * nen ba nhanh do khong mang bien so xuong TFT. Quet the Master de mo khan
     * cap thi man hinh khong hien bien so du CAM da doc duoc.
     */

    /* Nhanh 1: admin override. */
    gw_context_t ctx = base_ctx();
    ctx.admin_override = true;
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "51A12345");
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(strcmp(d.plate, "51A12345") == 0, "admin override van co plate");

    /* Nhanh 2: the Master. */
    ctx = base_ctx();
    ctx.card_is_master = true;
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "51A12345");
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(strcmp(d.plate, "51A12345") == 0, "the Master van co plate");

    /* Nhanh 3: the bi vo hieu hoa. */
    ctx = base_ctx();
    ctx.card_is_active = false;
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "51A12345");
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(strcmp(d.plate, "51A12345") == 0, "the vo hieu hoa van co plate");

    /* Nhanh 4: the khong ton tai. */
    ctx = base_ctx();
    ctx.card_known = false;
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "51A12345");
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(strcmp(d.plate, "51A12345") == 0, "the khong hop le van co plate");

    /* Nhanh 5: bai day. */
    ctx = base_ctx();
    ctx.free_slots = 0;
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "51A12345");
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(strcmp(d.plate, "51A12345") == 0, "bai day van co plate");

    /* Khong co OCR -> plate rong (khong phai rac). */
    ctx = base_ctx();
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(d.plate[0] == '\0', "khong co OCR -> plate rong");

    /* Bien so co dau cach / gach ngang phai duoc chuan hoa truoc khi gui. */
    ctx = base_ctx();
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "51a-123.45");
    gw_decide(GW_DIR_IN, &ctx, &d);
    CHECK(strcmp(d.plate, "51A12345") == 0, "plate da chuan hoa");
}

static void test_build_cmd(void) {
    printf("gw_build_cmd:\n");
    char buf[256];
    gw_decision_t d;

    gw_context_t ctx = base_ctx();
    snprintf(ctx.ocr_plate, sizeof(ctx.ocr_plate), "51A12345");
    gw_decide(GW_DIR_IN, &ctx, &d);

    size_t n = gw_build_cmd(&d, buf, sizeof(buf), "cmd_0001");
    CHECK(n > 0, "build_cmd tra do dai > 0");
    CHECK(strstr(buf, "\"servo\":\"OPEN\"") != NULL, "servo = OPEN");
    CHECK(strstr(buf, "\"hold_ms\":5000") != NULL, "hold_ms = 5000");
    CHECK(strstr(buf, "\"cmd_id\":\"cmd_0001\"") != NULL, "cmd_id dung");
    CHECK(buf[n - 1] == '}', "ket thuc bang }");
    /*
     * Bien so phai di trong truong RIENG `plate`, khong nhoi vao `tft_msg`.
     * Commit c964fd5 nhoi vao tft_msg va H7 ghi de ca dong goi y lan the RFID.
     */
    CHECK(strstr(buf, "\"plate\":\"51A12345\"") != NULL, "plate o truong rieng");
    CHECK(strstr(buf, "\"tft_msg\":\"51A12345\"") == NULL, "plate KHONG nhoi vao tft_msg");

    /* Parse lai frame vua build. */
    ndjson_frame_t f;
    CHECK(ndjson_parse_line(buf, &f), "parse lai frame cmd");
    CHECK(f.type == NDJSON_CMD, "type = cmd");
    CHECK(strcmp(f.servo, "OPEN") == 0, "servo parse dung");
    CHECK(strcmp(f.plate, "51A12345") == 0, "plate parse dung");

    /* Truong hop khong mo -> servo CLOSE. */
    ctx = base_ctx();
    ctx.free_slots = 0;
    gw_decide(GW_DIR_IN, &ctx, &d);
    n = gw_build_cmd(&d, buf, sizeof(buf), "cmd_0002");
    CHECK(n > 0 && strstr(buf, "\"servo\":\"CLOSE\"") != NULL, "full -> servo CLOSE");
    CHECK(ndjson_parse_line(buf, &f) && strcmp(f.servo, "CLOSE") == 0, "CLOSE parse dung");
}

static void test_mqtt_payload(void) {
    printf("MQTT payload shape:\n");
    /* Payload `slots/state` phai khop contracts/mqtt-topics/slots.schema.json. */
    parking_state_t state;
    parking_init(&state);
    parking_update_from_mask(&state, "1010011000");

    char mask[12];
    parking_to_mask(&state, mask, sizeof(mask));
    CHECK(strcmp(mask, "1010011000") == 0, "mask 10 ky tu");
    CHECK(parking_free_count(&state) == 6, "free = 6");

    char payload[512];
    int n = snprintf(payload, sizeof(payload),
                     "{\"ts\":1700000000,\"free_count\":%d,\"full\":%s,\"slots\":[",
                     parking_free_count(&state),
                     parking_is_full(&state) ? "true" : "false");
    for (int i = 0; i < GW_SLOT_COUNT; i++) {
        n += snprintf(payload + n, sizeof(payload) - (size_t)n, "%s{\"slot\":%d,\"occupied\":%s}",
                      (i > 0) ? "," : "", i + 1, state.occupied[i] ? "true" : "false");
    }
    n += snprintf(payload + n, sizeof(payload) - (size_t)n, "]}");
    CHECK(n > 0, "build payload slots");

    /* Kiem tra nhanh bang chuoi: 10 phan tu, co dau dau/cuoi dung. */
    CHECK(strstr(payload, "\"free_count\":6") != NULL, "payload co free_count");
    CHECK(strstr(payload, "\"full\":false") != NULL, "payload co full");
    CHECK(strstr(payload, "\"slot\":10") != NULL, "payload co slot 10");
}

static void test_master_uid(void) {
    printf("gw_is_master_uid:\n");
    CHECK(gw_is_master_uid("MASTER001"), "MASTER001 -> master");
    CHECK(gw_is_master_uid("master001"), "khong phan biet hoa thuong");
    CHECK(gw_is_master_uid("Master001"), "hoa thuong lan lon");
    CHECK(gw_is_master_uid("MASTER-001"), "dau '-' bi bo qua");
    CHECK(gw_is_master_uid(" MASTER001 "), "khoang trang bi bo qua");
    CHECK(!gw_is_master_uid("MASTER002"), "the thuong khac ma -> khong master");
    CHECK(!gw_is_master_uid("A1B2C3D4"), "UID hex -> khong master");
    CHECK(!gw_is_master_uid(""), "rong -> khong master");
    CHECK(!gw_is_master_uid(NULL), "NULL -> khong master");
    /* Mot UID hex that khong bao gio chua 'M', nen khong the nham. */
    CHECK(!gw_is_master_uid("DEADBEEF"), "hex toan chu -> khong master");
}

int main(void) {
    printf("=== firmware/esp32-s3-gateway core tests ===\n\n");
    test_normalize_plate();
    test_levenshtein();
    test_fuzzy_match();
    test_master_uid();
    test_decide_in();
    test_decide_out();
    test_plate_reaches_every_branch();
    test_build_cmd();
    test_mqtt_payload();

    printf("\n=== ket qua: %d pass, %d fail ===\n", g_pass, g_fail);
    return (g_fail == 0) ? 0 : 1;
}
