/**
 * @file cam_health.h
 * @brief Bao cao suc khoe node ESP32-CAM — portable C, khong phu thuoc ESP-IDF.
 *
 * Muc dich: khi chua co ESP32-S3, node CAM khong co duong nao de bao cao.
 * Ba cau hoi khong tai lieu nao tra loi thay duoc thi phai do tren board that:
 *
 *   1. Board co PSRAM khong (quyet dinh QVGA co du cho bien so o 45 cm).
 *   2. Flash LED co gay brownout khong (AI-Thinker cap 5V qua USB hay sut).
 *   3. Lan reset truoc la gi — nguon, panic, hay watchdog.
 *
 * Tang nay chi dinh dang so lieu do duoc thanh JSON; viec doc phan cung nam o
 * adapter (cam_port_bench.c). Nho vay no test duoc tren host.
 */
#ifndef CAM_HEALTH_H
#define CAM_HEALTH_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * Ly do reset, giu dung gia tri cua `esp_reset_reason_t` trong ESP-IDF de
 * adapter chi can ep kieu. Dinh nghia lai o day thay vi include esp_system.h
 * la de file nay bien dich duoc bang gcc thuong.
 */
typedef enum {
    CAM_RST_UNKNOWN = 0,
    CAM_RST_POWERON = 1,
    CAM_RST_EXT = 2,
    CAM_RST_SW = 3,
    CAM_RST_PANIC = 4,
    CAM_RST_INT_WDT = 5,
    CAM_RST_TASK_WDT = 6,
    CAM_RST_WDT = 7,
    CAM_RST_DEEPSLEEP = 8,
    CAM_RST_BROWNOUT = 9,
    CAM_RST_SDIO = 10,
} cam_reset_reason_t;

/** Trang thai PSRAM. */
typedef enum {
    /**
     * Build nay khong bat CONFIG_SPIRAM, nen khong the biet board co hay
     * khong. Khac han voi ABSENT: hoi "board co PSRAM khong" ma tra "khong"
     * khi chua he kiem tra la tra loi sai.
     */
    CAM_PSRAM_UNKNOWN_DISABLED = 0,
    CAM_PSRAM_ABSENT,  /**< Da kiem tra: board khong co PSRAM. */
    CAM_PSRAM_PRESENT, /**< Da kiem tra: co PSRAM. */
} cam_psram_state_t;

/** Moi thu do duoc tu board, do adapter dien vao. */
typedef struct {
    cam_reset_reason_t reset_reason;
    /** So lan reset vi brownout ke tu khi nap (dem trong NVS). */
    uint32_t brownout_count;
    cam_psram_state_t psram_state;
    /** Tong PSRAM phat hien duoc, byte. 0 = khong co hoac chua kiem tra. */
    uint32_t psram_bytes;
    /** PSRAM con trong, byte. 0 khi khong co PSRAM. */
    uint32_t psram_free_bytes;
    /** Heap noi bo con trong, byte. */
    uint32_t free_heap;
    /** Muc thap nhat tu luc boot, byte — bat duoc ro ri va dinh cao. */
    uint32_t min_free_heap;
    uint32_t uptime_sec;
    uint32_t frames_captured;
    uint32_t frames_failed;
    /**
     * Nhiet do chip. ESP32 classic khong co cam bien nhiet, nen phai co co
     * `chip_temp_valid` thay vi ghi NaN: JSON khong co NaN, va `isnan()` keo
     * theo -lm chi de kiem mot gia tri.
     */
    bool chip_temp_valid;
    float chip_temp_c;
} cam_health_t;

/** Nhan dung ten cho ly do reset, khong bao gio NULL. */
const char *cam_reset_reason_name(cam_reset_reason_t reason);

/**
 * Danh gia suc khoe thanh mot cau ket luan ngan.
 *
 * Tra ve chuoi tinh (khong cap phat), vi du:
 *   "ok"                    — khong co dau hieu xau
 *   "brownout:2"            — tung reset vi sut ap, con lap lai
 *   "panic"                 — lan truoc panic, can xem log
 */
const char *cam_health_verdict(const cam_health_t *h);

/**
 * Serialize suc khoe thanh mot dong JSON (khong kem '\n').
 *
 * @return so byte ghi (khong ke null), 0 neu buffer qua nho.
 */
size_t cam_health_build_json(const cam_health_t *h, char *out, size_t out_len);

/**
 * Uoc luong so khung QVGA JPEG vua trong vung heap cho truoc.
 *
 * Dung de canh bao truoc khi bat FRAMESIZE lon hon: JPEG QVGA that trong
 * khoang 10-20 KB, nhung VGA can gap bon lan. Tra ve 0 neu khong du.
 */
uint32_t cam_health_qvga_frames_capacity(uint32_t heap_bytes);

/**
 * Suc chua khung, tinh tu dung vung ma driver camera se dung
 * (PSRAM neu board co, nguoc lai heap noi bo).
 */
uint32_t cam_health_frame_capacity(const cam_health_t *h);

#ifdef __cplusplus
}
#endif

#endif /* CAM_HEALTH_H */
