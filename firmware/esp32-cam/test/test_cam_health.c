/**
 * @file test_cam_health.c
 * @brief Unit test cho cam_health — phan dinh dang suc khoe node CAM.
 *
 *   node tools/test-firmware.mjs
 *
 * Logic nay quyet dinh admin nhin thay gi khi mot node CAM chet. Sai o day
 * nghia la bao "ok" cho mot board dang brownout, nen cac ca xau duoc test
 * truoc cac ca tot.
 */

#include <stdio.h>
#include <string.h>

#include "cam_health.h"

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

static bool contains(const char *haystack, const char *needle) {
    return haystack != NULL && needle != NULL && strstr(haystack, needle) != NULL;
}

/** Moi truong nhieu hop le, de moi test chi phai sua dung thu no quan tam. */
static cam_health_t healthy(void) {
    cam_health_t h;
    memset(&h, 0, sizeof(h));
    h.reset_reason = CAM_RST_POWERON;
    h.brownout_count = 0;
    h.psram_state = CAM_PSRAM_ABSENT;
    h.psram_bytes = 0;
    h.psram_free_bytes = 0;
    h.free_heap = 120u * 1024u;
    h.min_free_heap = 100u * 1024u;
    h.uptime_sec = 30;
    h.chip_temp_valid = false;
    return h;
}

static void test_reset_names(void) {
    printf("cam_reset_reason_name:\n");
    CHECK(strcmp(cam_reset_reason_name(CAM_RST_POWERON), "poweron") == 0, "poweron");
    CHECK(strcmp(cam_reset_reason_name(CAM_RST_BROWNOUT), "brownout") == 0, "brownout");
    CHECK(strcmp(cam_reset_reason_name(CAM_RST_PANIC), "panic") == 0, "panic");
    CHECK(strcmp(cam_reset_reason_name(CAM_RST_TASK_WDT), "task_watchdog") == 0, "task_watchdog");
    /* Gia tri la khong nam trong enum phai ra "unknown", khong phai NULL. */
    CHECK(cam_reset_reason_name((cam_reset_reason_t)999) != NULL, "gia tri la -> khong NULL");
    CHECK(strcmp(cam_reset_reason_name((cam_reset_reason_t)999), "unknown") == 0, "gia tri la -> unknown");
}

static void test_verdict(void) {
    printf("cam_health_verdict:\n");

    cam_health_t h = healthy();
    CHECK(strcmp(cam_health_verdict(&h), "ok") == 0, "binh thuong -> ok");

    /* Brownout thang moi thu khac, ke ca khi reset reason la poweron. */
    h = healthy();
    h.brownout_count = 2;
    CHECK(strcmp(cam_health_verdict(&h), "brownout") == 0, "co brownout -> brownout");

    h = healthy();
    h.reset_reason = CAM_RST_PANIC;
    CHECK(strcmp(cam_health_verdict(&h), "panic") == 0, "panic -> panic");

    h = healthy();
    h.reset_reason = CAM_RST_INT_WDT;
    CHECK(strcmp(cam_health_verdict(&h), "watchdog") == 0, "int wdt -> watchdog");

    h = healthy();
    h.reset_reason = CAM_RST_TASK_WDT;
    CHECK(strcmp(cam_health_verdict(&h), "watchdog") == 0, "task wdt -> watchdog");

    h = healthy();
    h.min_free_heap = 4000;
    CHECK(strcmp(cam_health_verdict(&h), "low_memory") == 0, "heap thap -> low_memory");

    /* Bien: 8192 khong phai "thap" (dung nguong, khong vuot). */
    h = healthy();
    h.min_free_heap = 8192;
    CHECK(strcmp(cam_health_verdict(&h), "ok") == 0, "min_free_heap = 8192 -> ok");
    h.min_free_heap = 8191;
    CHECK(strcmp(cam_health_verdict(&h), "low_memory") == 0, "min_free_heap = 8191 -> low_memory");

    CHECK(strcmp(cam_health_verdict(NULL), "unknown") == 0, "NULL -> unknown");
}

static void test_capacity(void) {
    printf("cam_health_frame_capacity:\n");

    /* 0 heap, va moi thu duoi nguong du tru, phai ra 0 chu khong underflow. */
    CHECK(cam_health_qvga_frames_capacity(0) == 0, "heap 0 -> 0");
    CHECK(cam_health_qvga_frames_capacity(16u * 1024u) == 0, "heap = reserve -> 0");
    CHECK(cam_health_qvga_frames_capacity(1024) == 0, "heap nho hon reserve -> 0");

    /* 120 KB - 16 KB du tru = 104 KB / 20 KB = 5 khung. */
    CHECK(cam_health_qvga_frames_capacity(120u * 1024u) == 5, "heap 120KB -> 5 khung");

    /* Board khong PSRAM: tinh tu heap noi bo. */
    cam_health_t h = healthy();
    h.free_heap = 120u * 1024u;
    h.psram_state = CAM_PSRAM_ABSENT;
    CHECK(cam_health_frame_capacity(&h) == 5, "khong PSRAM -> tinh tu free_heap");

    /* Board co PSRAM: framebuffer nam o PSRAM, phai tinh tu do. */
    h = healthy();
    h.free_heap = 120u * 1024u;
    h.psram_state = CAM_PSRAM_PRESENT;
    h.psram_bytes = 4u * 1024u * 1024u;
    h.psram_free_bytes = 3u * 1024u * 1024u;
    /* 3 MB - 16 KB = ~3056 KB / 20 KB = 152 khung. */
    CHECK(cam_health_frame_capacity(&h) == 152, "co PSRAM -> tinh tu psram_free");

    /* Co PSRAM nhung chua doc duoc free -> roi ve heap noi bo, khong ra 0. */
    h = healthy();
    h.psram_state = CAM_PSRAM_PRESENT;
    h.psram_bytes = 4u * 1024u * 1024u;
    h.psram_free_bytes = 0;
    CHECK(cam_health_frame_capacity(&h) == 5, "PSRAM free = 0 -> roi ve heap noi bo");

    /*
     * Build chua bat PSRAM (UNKNOWN) khong duoc coi la "co PSRAM": driver
     * dang dung DRAM, nen suc chua phai tinh tu heap noi bo.
     */
    h = healthy();
    h.psram_state = CAM_PSRAM_UNKNOWN_DISABLED;
    h.free_heap = 120u * 1024u;
    CHECK(cam_health_frame_capacity(&h) == 5, "PSRAM chua kiem tra -> tinh tu heap noi bo");

    CHECK(cam_health_frame_capacity(NULL) == 0, "NULL -> 0");
}

static void test_json(void) {
    printf("cam_health_build_json:\n");
    char buf[512];

    cam_health_t h = healthy();
    h.psram_state = CAM_PSRAM_PRESENT;
    h.psram_bytes = 4u * 1024u * 1024u;
    h.psram_free_bytes = 3u * 1024u * 1024u;
    h.frames_captured = 12;
    h.frames_failed = 3;
    h.uptime_sec = 3600;

    size_t n = cam_health_build_json(&h, buf, sizeof(buf));
    CHECK(n > 0, "sinh duoc JSON");
    CHECK(n == strlen(buf), "tra ve dung do dai chuoi");
    CHECK(buf[0] == '{' && buf[n - 1] == '}', "bat dau { va ket thuc }");
    CHECK(contains(buf, "\"type\":\"health\""), "co type=health");
    CHECK(contains(buf, "\"verdict\":\"ok\""), "co verdict");
    CHECK(contains(buf, "\"reset\":\"poweron\""), "co reset");
    CHECK(contains(buf, "\"psram\":\"present\""), "psram = present");
    CHECK(contains(buf, "\"qvga_capacity\":152"), "qvga_capacity dung");
    CHECK(contains(buf, "\"frames_captured\":12"), "frames_captured dung");
    CHECK(contains(buf, "\"chip_temp_c\":null"), "khong co nhiet do -> null");

    /* Co nhiet do thi phai ra so, khong phai null. */
    h.chip_temp_valid = true;
    h.chip_temp_c = 41.5f;
    n = cam_health_build_json(&h, buf, sizeof(buf));
    CHECK(n > 0, "co nhiet do -> sinh duoc");
    CHECK(contains(buf, "\"chip_temp_c\":41.5"), "nhiet do 41.5");
    CHECK(!contains(buf, "null"), "khong con null khi moi truong deu hop le");

    /* Buffer qua nho: phai that bai sach se, khong tra ve JSON cut. */
    char tiny[16];
    CHECK(cam_health_build_json(&h, tiny, sizeof(tiny)) == 0, "buffer nho -> 0");
    CHECK(tiny[0] == '\0', "buffer nho -> chuoi rong");

    CHECK(cam_health_build_json(NULL, buf, sizeof(buf)) == 0, "NULL input -> 0");
    CHECK(cam_health_build_json(&h, NULL, 0) == 0, "NULL output -> 0");
}

static void test_json_brownout_visible(void) {
    printf("cam_health_build_json (brownout):\n");
    char buf[512];

    /* Truong hop quan trong nhat: admin phai thay brownout trong payload. */
    cam_health_t h = healthy();
    h.brownout_count = 7;
    h.reset_reason = CAM_RST_BROWNOUT;
    size_t n = cam_health_build_json(&h, buf, sizeof(buf));
    CHECK(n > 0, "sinh duoc JSON");
    CHECK(contains(buf, "\"verdict\":\"brownout\""), "verdict = brownout");
    CHECK(contains(buf, "\"reset\":\"brownout\""), "reset = brownout");
    CHECK(contains(buf, "\"brownout_count\":7"), "brownout_count = 7");
    CHECK(contains(buf, "\"psram\":\"absent\""), "khong PSRAM -> absent");

    /*
     * Che do bench ton tai de tra loi "board co PSRAM khong". Build chua bat
     * PSRAM phai ra "unknown_disabled", khong duoc bao "absent".
     */
    h = healthy();
    h.psram_state = CAM_PSRAM_UNKNOWN_DISABLED;
    CHECK(cam_health_build_json(&h, buf, sizeof(buf)) > 0, "unknown -> sinh duoc");
    CHECK(contains(buf, "\"psram\":\"unknown_disabled\""), "build chua bat PSRAM -> unknown_disabled");
}

int main(void) {
    printf("=== esp32_cam_health ===\n");
    test_reset_names();
    test_verdict();
    test_capacity();
    test_json();
    test_json_brownout_visible();

    printf("\n%d pass, %d fail\n", g_pass, g_fail);
    return g_fail == 0 ? 0 : 1;
}
