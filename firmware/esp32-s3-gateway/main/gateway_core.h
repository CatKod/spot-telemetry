/**
 * @file gateway_core.h
 * @brief Logic quyet dinh mo/deny cong cua ESP32-S3 (MQTT Gateway) — portable C.
 *
 * Khong phu thuoc ESP-IDF: khong co MQTT client, khong co UART. Nhan su kien
 * (RFID, OCR) va tra ve quyet dinh + lenh servo/UI.
 *
 * Contract tham chieu:
 *   - contracts/uart-protocol/s3-to-h7.schema.json  (lenh servo/TFT)
 *   - contracts/mqtt-topics/gate-event.schema.json    (event phat len MQTT)
 *   - contracts/mqtt-topics/slots.schema.json
 */
#ifndef GATEWAY_CORE_H
#define GATEWAY_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GW_SLOT_COUNT 10
#define GW_MAX_PLATE 20
#define GW_MAX_UID 20
#define GW_MAX_TFT_MSG 64

/** Huong quet the. */
typedef enum {
    GW_DIR_IN = 0,
    GW_DIR_OUT = 1,
} gw_direction_t;

/** Hanh dong da thuc hien tai cong (khop enum `gate_action_taken` trong DB). */
typedef enum {
    GW_ACTION_OPENED_AUTO = 0,
    GW_ACTION_OPENED_ADMIN,
    GW_ACTION_DENIED_FULL,
    GW_ACTION_DENIED_MISMATCH,
} gw_action_t;

/** Trang thai cong sau khi quyet dinh. */
typedef enum {
    GW_GATE_CLOSED = 0,
    GW_GATE_OPEN,
} gw_gate_state_t;

/** Ket qua quyet dinh mo cong. */
typedef struct {
    bool open;                /**< true = phai mo servo */
    gw_action_t action;       /**< Hanh dong ghi vao gate_events */
    gw_gate_state_t gate;     /**< Trang thai cong sau quyet dinh */
    bool needs_review;        /**< true = can admin xac nhan */
    char plate[GW_MAX_PLATE]; /**< Bien so OCR (da chuan hoa), rong neu khong co */
    char tft_msg[GW_MAX_TFT_MSG];
    char tft_color[8];        /**< GREEN / RED / YELLOW / BLUE / WHITE */
    long hold_ms;             /**< Thoi gian giu barrier mo (chong kep) */
} gw_decision_t;

/**
 * Nguon su lieu quyet dinh. Firmware khong duoc tu goi Supabase — S3 nhan
 * quyet dinh tu `mqtt-bridge` qua topic `gate/command`.
 */
typedef struct {
    /** So o trong hien tai (0..10). */
    int free_slots;
    /** Trang thai the RFID. */
    bool card_known;          /**< the co trong DB hay khong */
    bool card_is_master;      /**< the Master (mo khoa emergency) */
    bool card_is_active;      /**< the con hieu luc hay bi vo hieu hoa */
    /** Bien so da luu trong session (cho chuyen OUT). */
    char session_plate[GW_MAX_PLATE];
    /** Bien so OCR vua doc (cho chuyen IN). */
    char ocr_plate[GW_MAX_PLATE];
    /** Do tin cay OCR (0..1). Neu < 0.6 -> UNVERIFIED. */
    float ocr_confidence;
    /** Admin da lenh override (OVERRIDE_ALLOW). */
    bool admin_override;
} gw_context_t;

/**
 * Chuan hoa bien so: viet hoa, bo khoang trang, dau cach, dau '-', dau '.'.
 * Ket qua ghi vao `out` (dat `GW_MAX_PLATE` byte). Tra true neu con ky tu.
 */
bool gw_normalize_plate(const char *in, char *out, size_t out_len);

/**
 * Levenshtein distance giua 2 chuoi (case-sensitive; chuan hoa truoc khi goi).
 */
int gw_levenshtein(const char *a, const char *b);

/**
 * True neu 2 bien so khop (chuoi bang nhau hoac sai <= 1 ky tu).
 */
bool gw_plate_fuzzy_match(const char *a, const char *b, int max_distance);

/**
 * True neu `uid` la the Master.
 *
 * Contract `contracts/uart-protocol/README.md` muc 4.3 chot the Master la
 * `MASTER001`. Ham la so sanh chuoi chu khong phai "khac hex nen la master":
 * UID RC522 that su la hex, va mot UID thuong khong bao gio chua 'M'.
 *
 * Chuan hoa: so sanh khong phan biet hoa thuong, va so sanh ca dang khong co
 * `MASTER00` — mot so dau doc RFID chi tra 4 byte hex, nhung khi the duoc nap
 * bang chuoi ASCII thi `rc522` doc ra dung chu. `MASTER001` luu o the la ASCII
 * nen day la dang that su xuat hien.
 */
bool gw_is_master_uid(const char *uid);

/**
 * Quyet dinh mo/deny cong.
 *
 * Thu tu uu tien:
 *   1. Admin override -> luon mo.
 *   2. The Master -> luon mo (kehi bai day).
 *   3. Chuyen IN: bai day -> DENIED_FULL; co OCR -> mo; khong co OCR ->
 *      fallback RFID (van mo, plate_verified=false).
 *   4. Chuyen OUT: so sanh bien so OCR voi bien so luc vao. Sai > 1 ky tu ->
 *      DENIED_MISMATCH (can admin).
 */
void gw_decide(gw_direction_t dir, const gw_context_t *ctx, gw_decision_t *out);

/**
 * Serialize quyet dinh thanh frame `cmd` (S3 -> H7).
 * @return so byte ghi (khong ke null), 0 neu loi.
 */
size_t gw_build_cmd(const gw_decision_t *decision, char *out, size_t out_len, const char *cmd_id);

#ifdef __cplusplus
}
#endif

#endif /* GATEWAY_CORE_H */
