/**
 * @file cam_core.h
 * @brief Logic OCR stub cua ESP32-CAM — portable C.
 *
 * Khong phu thuoc ESP-IDF. Phan tach:
 *   - `cam_core`: quyet dinh duoc bao loi hay thanh cong, xu ly confidence.
 *   - Adapter (file rieng): chup anh, nhan dien bien so that, upload Storage.
 *
 * Contract: contracts/uart-protocol/s3-cam.schema.json
 */
#ifndef CAM_CORE_H
#define CAM_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CAM_MAX_PLATE 20
#define CAM_MAX_REQ_ID 40
#define CAM_MAX_ERROR 40

/** Ngưỡng confidence duoi do -> danh dau UNVERIFIED. */
#define CAM_MIN_CONFIDENCE 0.60f

/** Ket qua xu ly mot yeu cau chup. */
typedef enum {
    CAM_RESULT_OK = 0,        /**< Doc duoc bien so */
    CAM_RESULT_LOW_CONF,      /**< Doc duoc nhung confidence thap */
    CAM_RESULT_NO_PLATE,      /**< Khong tim thay bien so trong anh */
    CAM_RESULT_TIMEOUT,       /**< Qua thoi gian cho */
    CAM_RESULT_ERROR,         /**< Loi camera / upload */
} cam_result_t;

/** Ket qua xu ly. */
typedef struct {
    cam_result_t result;
    char req_id[CAM_MAX_REQ_ID];
    char plate[CAM_MAX_PLATE];
    float confidence;
    char error[CAM_MAX_ERROR]; /**< Chuoi loi khi result != CAM_RESULT_OK */
    bool timeout;
} cam_outcome_t;

/**
 * Quyet dinh ket qua tu du lieu OCR thuoc.
 *
 * @param req_id      ID yeu cau (echo lai trong moi cau tra loi).
 * @param plate       Bien so OCR (co the rong).
 * @param confidence  Do tin cay 0..1.
 * @param has_plate   true neu camera tim thay vung bien so.
 * @param timed_out   true neu qua thoi gian cho.
 * @param out         Ket qua.
 */
void cam_evaluate(const char *req_id, const char *plate, float confidence, bool has_plate,
                  bool timed_out, cam_outcome_t *out);

/**
 * Chuan hoa bien so OCR (viet hoa, bo ky tu khong phai alphanumeric).
 * @return true neu con ky tu.
 */
bool cam_normalize_plate(const char *in, char *out, size_t out_len);

/**
 * Serialize ket qua thanh frame `ocr_result` (CAM -> S3).
 * @return so byte ghi (khong ke null), 0 neu loi.
 */
size_t cam_build_ocr_result(const cam_outcome_t *outcome, char *out, size_t out_len);

/**
 * Serialize ket qua thanh frame `ocr_error` (CAM -> S3).
 */
size_t cam_build_ocr_error(const cam_outcome_t *outcome, char *out, size_t out_len);

/**
 * Parse mot dong NDJSON `capture` (S3 -> CAM).
 *
 * Chi nhan frame `type":"capture"`. Frame khac hoac thieu `req_id` -> false.
 *
 * @param line        Mot dong JSON, null terminated.
 * @param out_req_id  Buffer nhan `req_id` (echo lai trong cau tra loi).
 * @param req_id_len  Kich thuoc buffer.
 * @param out_flash   Nhan co bat flash LED hay khong (co the NULL).
 * @return true neu la frame `capture` hop le.
 */
bool cam_parse_capture(const char *line, char *out_req_id, size_t req_id_len, bool *out_flash);

#ifdef __cplusplus
}
#endif

#endif /* CAM_CORE_H */
