/**
 * @file test_wifi_select.c
 * @brief Unit test host (gcc, khong can board) cho state machine chon Wi-Fi.
 *
 * Chay qua `pnpm test:firmware` (xem tools/test-firmware.mjs).
 *
 * Trong tam:
 *  - SSID "." (mot dau cham) PHAI hop le — day la mang thu 2 that trong he
 *    thong, va moi kiem tra kieu `strlen > 1` se loai nham no.
 *  - Thu tu: slot da nho truoc, roi slot con lai.
 *  - Chi ghi NVS khi mang vua vao khac mang da nho.
 *  - Het luot -> AP_FALLBACK (khong bao gio ket o TRYING).
 *  - `last_idx` rac/am/qua lon khong lam doc ngoai mang.
 */

#include <stdio.h>
#include <string.h>

#include "wifi_select.h"

static int g_pass;
static int g_fail;

#define CHECK(cond, msg)                              \
    do {                                              \
        if (cond) {                                   \
            g_pass++;                                 \
            printf("  [ok]   %s\n", (msg));           \
        } else {                                      \
            g_fail++;                                 \
            printf("  [FAIL] %s\n", (msg));           \
        }                                             \
    } while (0)

static void test_ssid_validation(void) {
    printf("SSID hop le:\n");
    /* Ca dung quan trong nhat: SSID "." (mot ky tu). */
    CHECK(wifi_select_ssid_valid("."), "SSID \".\" (1 ky tu) hop le");
    CHECK(wifi_select_ssid_valid("Tang2"), "SSID \"Tang2\" hop le");
    CHECK(!wifi_select_ssid_valid(""), "SSID rong KHONG hop le");
    CHECK(!wifi_select_ssid_valid(NULL), "SSID NULL KHONG hop le");

    char ssid32[33];
    (void)memset(ssid32, 'A', 32);
    ssid32[32] = '\0';
    CHECK(wifi_select_ssid_valid(ssid32), "SSID 32 ky tu hop le (toi da chuan)");

    char ssid33[34];
    (void)memset(ssid33, 'A', 33);
    ssid33[33] = '\0';
    CHECK(!wifi_select_ssid_valid(ssid33), "SSID 33 ky tu KHONG hop le");
}

static void test_pass_validation(void) {
    printf("Password hop le:\n");
    CHECK(wifi_select_pass_valid(""), "password rong (mang mo) hop le");
    CHECK(wifi_select_pass_valid(NULL), "password NULL hop le");
    /* Chuoi gia, khong phai mat khau that: chi de dem do dai. */
    CHECK(wifi_select_pass_valid("abcdefghijklmno"), "password 15 ky tu hop le");

    char pass65[66];
    (void)memset(pass65, 'x', 65);
    pass65[65] = '\0';
    CHECK(!wifi_select_pass_valid(pass65), "password 65 ky tu KHONG hop le");
}

static void test_build_list(void) {
    printf("Dung danh sach:\n");
    wifi_select_list_t list;
    int n = wifi_select_build(&list, "Tang2", "pw0", ".", "pw1");
    CHECK(n == 2, "2 mang hop le -> count = 2");
    CHECK(strcmp(list.ap[0].ssid, "Tang2") == 0, "slot 0 = Tang2 (giu thu tu uu tien)");
    CHECK(strcmp(list.ap[1].ssid, ".") == 0, "slot 1 = \".\" nguyen ven");
    CHECK(strcmp(list.ap[1].pass, "pw1") == 0, "password slot 1 giu nguyen");

    /* Slot 0 rong -> slot 1 don len thanh slot 0. */
    n = wifi_select_build(&list, "", "", ".", "pw1");
    CHECK(n == 1, "slot 0 rong -> chi con 1 mang");
    CHECK(strcmp(list.ap[0].ssid, ".") == 0, "mang \".\" don len slot 0");

    /* Ca hai rong. */
    n = wifi_select_build(&list, "", "", "", "");
    CHECK(n == 0, "ca hai slot rong -> count = 0");

    /* SSID 32 byte: khong bi cat mat NUL. */
    char ssid32[33];
    (void)memset(ssid32, 'B', 32);
    ssid32[32] = '\0';
    n = wifi_select_build(&list, ssid32, "p", "", "");
    CHECK(n == 1 && strlen(list.ap[0].ssid) == 32, "SSID 32 byte copy khong mat NUL");
}

static void test_clamp(void) {
    printf("Clamp last_idx:\n");
    CHECK(wifi_select_clamp_idx(-5, 2) == 0, "last_idx am -> 0");
    CHECK(wifi_select_clamp_idx(99, 2) == 0, "last_idx qua lon -> 0");
    CHECK(wifi_select_clamp_idx(1, 2) == 1, "last_idx hop le giu nguyen");
    CHECK(wifi_select_clamp_idx(0, 0) == 0, "count = 0 -> 0 (khong chia cho 0)");
    CHECK(wifi_select_clamp_idx(7, 2) == 0, "gia tri rac (Flash 0xFF) -> 0");
}

static void test_order(void) {
    printf("Thu tu thu:\n");
    int order[WIFI_SELECT_MAX_AP];

    int n = wifi_select_order(0, 2, order);
    CHECK(n == 2, "2 slot -> ghi 2 phan tu");
    CHECK(order[0] == 0 && order[1] == 1, "last_idx=0 -> thu slot 0 roi slot 1");

    n = wifi_select_order(1, 2, order);
    CHECK(n == 2, "2 slot -> ghi 2 phan tu (last=1)");
    CHECK(order[0] == 1 && order[1] == 0, "last_idx=1 -> thu slot 1 roi slot 0");

    n = wifi_select_order(0, 1, order);
    CHECK(n == 1 && order[0] == 0, "1 slot -> chi slot 0");

    n = wifi_select_order(5, 2, order);
    CHECK(n == 2 && order[0] == 0, "last_idx rac -> thu slot 0 truoc");
}

static void test_should_persist(void) {
    printf("Dieu kien ghi NVS:\n");
    CHECK(!wifi_select_should_persist(0, 0), "vao dung mang cu (0==0) -> KHONG ghi");
    CHECK(!wifi_select_should_persist(1, 1), "vao dung mang cu (1==1) -> KHONG ghi");
    CHECK(wifi_select_should_persist(0, 1), "doi sang mang 1 -> GHI");
    CHECK(wifi_select_should_persist(1, 0), "doi sang mang 0 -> GHI");
    CHECK(!wifi_select_should_persist(0, -1), "chua vao duoc mang nao -> KHONG ghi");
}

static void test_state_machine_first_ok(void) {
    printf("State machine — vao duoc mang dau tien:\n");
    wifi_select_list_t list;
    (void)wifi_select_build(&list, "Tang2", "pw0", ".", "pw1");

    wifi_select_ctx_t ctx;
    wifi_select_init(&ctx, &list, 0);
    CHECK(ctx.state == WIFI_SELECT_TRYING, "sau init = trying");
    CHECK(wifi_select_current_idx(&ctx) == 0, "thu slot 0 truoc (last_idx=0)");

    wifi_select_on_success(&ctx);
    CHECK(ctx.state == WIFI_SELECT_STA_OK, "co IP -> sta_ok");
    CHECK(ctx.success_idx == 0, "success_idx = 0");
    CHECK(!wifi_select_need_persist(&ctx), "mang cu == mang vua vao -> khong ghi NVS");
    CHECK(wifi_select_current_idx(&ctx) == -1, "ket thuc -> khong con slot can thu");
}

static void test_state_machine_failover(void) {
    printf("State machine — slot 0 hong, sang slot 1 (SSID \".\"):\n");
    wifi_select_list_t list;
    (void)wifi_select_build(&list, "Tang2", "pw0", ".", "pw1");

    wifi_select_ctx_t ctx;
    wifi_select_init(&ctx, &list, 0);
    wifi_select_on_failure(&ctx);
    CHECK(ctx.state == WIFI_SELECT_TRYING, "that bai slot 0 -> van trying");
    CHECK(wifi_select_current_idx(&ctx) == 1, "sang slot 1 (\".\")");
    CHECK(strcmp(ctx.list.ap[wifi_select_current_idx(&ctx)].ssid, ".") == 0,
          "slot dang thu dung la \".\"");

    wifi_select_on_success(&ctx);
    CHECK(ctx.state == WIFI_SELECT_STA_OK, "vao duoc slot 1 -> sta_ok");
    CHECK(ctx.success_idx == 1, "success_idx = 1");
    CHECK(wifi_select_need_persist(&ctx), "mang vua vao (1) khac mang nho (0) -> GHI NVS");
}

static void test_state_machine_all_fail(void) {
    printf("State machine — ca hai hong -> SoftAP:\n");
    wifi_select_list_t list;
    (void)wifi_select_build(&list, "Tang2", "pw0", ".", "pw1");

    wifi_select_ctx_t ctx;
    wifi_select_init(&ctx, &list, 1);
    CHECK(wifi_select_current_idx(&ctx) == 1, "last_idx=1 -> thu slot 1 truoc");
    wifi_select_on_failure(&ctx);
    CHECK(wifi_select_current_idx(&ctx) == 0, "hong slot 1 -> sang slot 0");
    wifi_select_on_failure(&ctx);
    CHECK(ctx.state == WIFI_SELECT_AP_FALLBACK, "hong ca hai -> ap_fallback");
    CHECK(wifi_select_current_idx(&ctx) == -1, "ap_fallback -> khong thu them");
    CHECK(ctx.success_idx == -1, "khong co mang nao thanh cong");
    CHECK(!wifi_select_need_persist(&ctx), "khong vao duoc mang -> khong ghi NVS");
}

static void test_state_machine_no_ap(void) {
    printf("State machine — danh sach rong:\n");
    wifi_select_list_t list;
    (void)wifi_select_build(&list, "", "", "", "");

    wifi_select_ctx_t ctx;
    wifi_select_init(&ctx, &list, 0);
    CHECK(ctx.state == WIFI_SELECT_AP_FALLBACK, "khong co mang nao -> di thang SoftAP");
    CHECK(wifi_select_current_idx(&ctx) == -1, "khong co slot can thu");
}

static void test_state_machine_single_ap(void) {
    printf("State machine — chi 1 mang:\n");
    wifi_select_list_t list;
    (void)wifi_select_build(&list, "", "", ".", "pw1");

    wifi_select_ctx_t ctx;
    wifi_select_init(&ctx, &list, 0);
    CHECK(wifi_select_current_idx(&ctx) == 0, "mang don len slot 0 duoc thu truoc");
    wifi_select_on_failure(&ctx);
    CHECK(ctx.state == WIFI_SELECT_AP_FALLBACK, "chi 1 mang hong -> ap_fallback");

    wifi_select_ctx_t ctx2;
    wifi_select_init(&ctx2, &list, 0);
    wifi_select_on_success(&ctx2);
    CHECK(ctx2.success_idx == 0, "vao duoc slot 0");
    /* last_idx doc tu NVS la 0 va slot vao duoc cung la 0 -> khong ghi. */
    CHECK(!wifi_select_need_persist(&ctx2), "chi 1 mang, vao slot 0 -> khong ghi NVS");
}

static void test_state_name(void) {
    printf("Ten trang thai:\n");
    CHECK(strcmp(wifi_select_state_name(WIFI_SELECT_IDLE), "idle") == 0, "idle");
    CHECK(strcmp(wifi_select_state_name(WIFI_SELECT_TRYING), "trying") == 0, "trying");
    CHECK(strcmp(wifi_select_state_name(WIFI_SELECT_STA_OK), "sta_ok") == 0, "sta_ok");
    CHECK(strcmp(wifi_select_state_name(WIFI_SELECT_AP_FALLBACK), "ap_fallback") == 0,
          "ap_fallback");
    CHECK(strcmp(wifi_select_state_name((wifi_select_state_t)99), "unknown") == 0,
          "gia tri la -> unknown (khong NULL)");
}

static void test_idempotent_calls(void) {
    printf("Goi lap lai khong pha trang thai:\n");
    wifi_select_list_t list;
    (void)wifi_select_build(&list, "Tang2", "pw0", ".", "pw1");
    wifi_select_ctx_t ctx;
    wifi_select_init(&ctx, &list, 0);
    wifi_select_on_success(&ctx);
    const int idx_after = ctx.success_idx;

    /* Driver co the bao that bai sau khi da thanh cong (event roi rac). */
    wifi_select_on_failure(&ctx);
    CHECK(ctx.state == WIFI_SELECT_STA_OK, "on_failure sau khi da sta_ok -> khong ha cap");
    CHECK(ctx.success_idx == idx_after, "success_idx khong doi");

    /* Hoac bao thanh cong lan nua. */
    wifi_select_on_success(&ctx);
    CHECK(ctx.success_idx == idx_after, "on_success lap lai -> success_idx giu nguyen");
}

int main(void) {
    printf("=== test_wifi_select (state machine chon Wi-Fi, host build) ===\n");

    test_ssid_validation();
    test_pass_validation();
    test_build_list();
    test_clamp();
    test_order();
    test_should_persist();
    test_state_machine_first_ok();
    test_state_machine_failover();
    test_state_machine_all_fail();
    test_state_machine_no_ap();
    test_state_machine_single_ap();
    test_state_name();
    test_idempotent_calls();

    printf("\n%d passed, %d failed\n", g_pass, g_fail);
    if (g_fail > 0) {
        printf("[FAIL] test_wifi_select\n");
        return 1;
    }
    printf("[OK] test_wifi_select pass het\n");
    return 0;
}
