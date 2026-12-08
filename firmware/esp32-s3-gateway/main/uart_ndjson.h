/**
 * @file uart_ndjson.h
 * @brief Parser/serializer NDJSON cho UART 115200 — portable C.
 *
 * Khong phu thuoc HAL: nhan byte vao, tach theo '\n', parse tung dong JSON.
 * Toan bo parse JSON viet tay (khong dung thu vien ngoai) de khong keo theo
 * kich thuoc firmware va vi kiem so duoc thu tuc nghiem ngac.
 *
 * Contract: contracts/uart-protocol/ (h7-to-s3, s3-to-h7, s3-cam, s3-p4)
 */
#ifndef UART_NDJSON_H
#define UART_NDJSON_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define UART_NDJSON_MAX_LINE 256
#define PARKING_NDJSON_MAX_OCCUPIED 10

/**
 * Kieu du lieu cua frame sau khi parse.
 *
 * Chi giu nhung truong ma contract dinh nghia. Cac truong khac bi bo qua.
 */
typedef enum {
    NDJSON_UNKNOWN = 0,
    NDJSON_SLOTS,       /**< H7 -> S3 */
    NDJSON_GATE_TRIGGER,/**< H7 -> S3 */
    NDJSON_RFID,        /**< H7 -> S3 */
    NDJSON_HEARTBEAT,   /**< H7 -> S3 */
    NDJSON_CMD,         /**< S3 -> H7 */
    NDJSON_HEARTBEAT_ACK,/**< S3 -> H7 */
    NDJSON_CAPTURE,     /**< S3 <-> CAM */
    NDJSON_OCR_RESULT,  /**< CAM -> S3 */
    NDJSON_OCR_ERROR,   /**< CAM -> S3 */
    NDJSON_CTX,         /**< S3 -> P4 */
    NDJSON_TOOL_REQ,    /**< P4 -> S3 */
    NDJSON_TOOL_RES,    /**< S3 -> P4 */
} ndjson_type_t;

/** Frame da parse. */
typedef struct {
    ndjson_type_t type;

    /* slots */
    char mask[12];        /**< 10 ky tu + null */
    int free_count;

    /* gate_trigger */
    bool present;
    bool has_distance;
    int distance_cm;

    /* rfid */
    char uid[20];         /**< hex, rong neu khong doc duoc */
    char dir[4];          /**< "IN" / "OUT" */

    /* heartbeat */
    long uptime_sec;
    bool has_uptime;
    char err[64];

    /* cmd */
    char servo[8];        /**< OPEN / CLOSE / HOLD */
    char tft_msg[64];
    char tft_color[8];
    bool has_hold_ms;
    long hold_ms;
    char cmd_id[40];

    /* capture / ocr */
    char req_id[40];
    bool flash;
    char plate[20];
    float conf;
    bool has_conf;
    char error[40];
    bool timeout;

    /* ctx */
    int free_ctx;
    uint8_t occupied[PARKING_NDJSON_MAX_OCCUPIED];
    int occupied_count;
    char gate[8];

    /* tool_req / tool_res */
    char tool[16];
    char arg[40];
    bool ok;
} ndjson_frame_t;

#define PARKING_NDJSON_MAX_OCCUPIED 10

/**
 * Read a frame from a buffer line (null terminated).
 *
 * @return true if parsed successfully and `out->type != NDJSON_UNKNOWN`.
 */
bool ndjson_parse_line(const char *line, ndjson_frame_t *out);

/**
 * Serialize frame `slots` (H7 -> S3).
 * @return so byte da ghi (khong ke null terminator), 0 neu loi.
 */
size_t ndjson_build_slots(char *out, size_t out_len, const char *mask, int free_count);

/**
 * Serialize frame `gate_trigger`.
 */
size_t ndjson_build_gate_trigger(char *out, size_t out_len, bool present, bool has_distance,
                                 int distance_cm);

/**
 * Serialize frame `rfid`.
 */
size_t ndjson_build_rfid(char *out, size_t out_len, const char *uid, const char *dir);

/**
 * Serialize frame `heartbeat` (H7 -> S3).
 */
size_t ndjson_build_heartbeat(char *out, size_t out_len, long uptime_sec, const char *err);

/**
 * Serialize frame `cmd` (S3 -> H7).
 */
size_t ndjson_build_cmd(char *out, size_t out_len, const char *servo, const char *tft_msg,
                         const char *tft_color, bool has_hold_ms, long hold_ms,
                         const char *cmd_id);

/** Serialize frame `capture` (S3 -> CAM). */
size_t ndjson_build_capture(char *out, size_t out_len, const char *req_id, bool flash);

/** Serialize frame `ocr_result` (CAM -> S3). */
size_t ndjson_build_ocr_result(char *out, size_t out_len, const char *req_id,
                               const char *plate, float conf);

/** Serialize frame `ocr_error` (CAM -> S3). */
size_t ndjson_build_ocr_error(char *out, size_t out_len, const char *req_id,
                              const char *error);

#ifdef __cplusplus
}
#endif

#endif /* UART_NDJSON_H */
