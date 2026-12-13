/* SPDX-License-Identifier: GPL-3.0-only */
/**
 * @file p4_ctx_link.h
 * @brief Nua "thuan C" cua duong UART2 <-> ESP32-S3: parse `ctx` / `tool_res`,
 *        serialize `tool_req`. KHONG phu thuoc ESP-IDF nen test duoc tren host.
 *
 * Contract: `contracts/uart-protocol/s3-p4.schema.json`.
 *
 * Vi sao tach file: driver UART (port_link_s3.c) can chan, task va IDF; con
 * dinh dang frame thi khong. Tach ra day thi `tools/test-firmware.mjs` chay
 * duoc toan bo luat parse tren laptop, khong can board — va mot loi parse
 * khong con phai "nap thu roi nhin log".
 *
 * `ctx` la nguon du lieu DUY NHAT cua chatbot: P4 khong goi Supabase truc
 * tiep (contract README muc 4.5). Moi thu model can tra loi deu phai den tu
 * day hoac tu `tool_res`.
 */
#ifndef P4_CTX_LINK_H
#define P4_CTX_LINK_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** So o do cua bai — co dinh theo contract (`free` 0..10, `occupied` 1..10). */
#define P4_LINK_SLOT_COUNT 10
/** Du dai 1 dong NDJSON; frame `ctx` day du ~ 120 byte. */
#define P4_LINK_LINE_MAX 320
/** Do dai `req_id` dung chung giua tool_req va tool_res. */
#define P4_LINK_REQ_ID_MAX 32

/** Trang thai bai do P4 giu lai, cap nhat moi khi S3 day `ctx` xuong. */
typedef struct {
    bool    valid;          /**< false cho toi khi nhan duoc ctx dau tien */
    int     free_count;     /**< `free` nguyen ban tu frame */
    int     occupied_count; /**< so phan tu cua `occupied` */
    uint8_t occupied[P4_LINK_SLOT_COUNT]; /**< so o 1..10 (khong phai chi so) */
    bool    gate_open;      /**< gate == "OPEN" */
    long    ts;             /**< Unix giay, 0 neu S3 khong gui */
    int     recent_count;   /**< so xe vao gan day (0..5) */
    char    recent_plate[16]; /**< bien so cua lan vao MOI NHAT, "" neu khong co */
} p4_ctx_t;

/** Loai frame nhan duoc tu S3. */
typedef enum {
    P4_LINK_MSG_NONE = 0,
    P4_LINK_MSG_CTX,
    P4_LINK_MSG_TOOL_RES,
} p4_link_msg_type_t;

/** Mot frame da parse. Truong nao khong thuoc loai frame thi bang 0 / "". */
typedef struct {
    p4_link_msg_type_t type;

    /* P4_LINK_MSG_CTX */
    p4_ctx_t ctx;

    /* P4_LINK_MSG_TOOL_RES */
    char req_id[P4_LINK_REQ_ID_MAX];
    bool ok;
    bool has_data_free;  /**< `data.free` co mat */
    int  data_free;
    char reason[40];     /**< `data.reason` khi ok=false */
} p4_link_msg_t;

/** Xoa trang thai bai (dung truoc lan cap nhat dau tien). */
void p4_ctx_reset(p4_ctx_t *ctx);

/**
 * Parse mot dong NDJSON tu S3.
 *
 * Chi nhan `ctx` va `tool_res` (chieu S3 -> P4). `tool_req` la chieu nguoc lai
 * nen mot dong nhu vay tu S3 la loi cua ben kia, khong phai frame hop le o day.
 *
 * @return true neu `out->type != P4_LINK_MSG_NONE`.
 */
bool p4_link_parse(const char *line, p4_link_msg_t *out);

/**
 * Serialize `tool_req` (P4 -> S3).
 *
 * `arg` NULL hoac "" nghia la khong co doi so — contract cho phep `arg:null`,
 * va gui `null` thi dung nghia hon la bo han truong di.
 *
 * @return so byte da ghi (khong ke null), 0 neu loi hoac khong du cho.
 */
size_t p4_link_build_tool_req(char *out, size_t out_len, const char *tool, const char *arg,
                              const char *req_id);

/**
 * True neu `tool` la mot trong 3 gia tri cua contract (`GET_SLOTS`,
 * `CHECK_CARD`, `GET_SESSION`). Ten ngoai tap thi khong duoc gui len: S3 se
 * tra `unknown_tool` va nguoi dung nhan mot cau "khong ho tro" kho hieu.
 */
bool p4_link_tool_valid(const char *tool);

/**
 * Tach mot dong hoan chinh tu bo dem byte tho.
 *
 * Cam `\n` roi di; cat bo `\r` o cuoi de frame gui bang terminal van parse
 * duoc. Dong rong bi bo qua.
 *
 * @param buf   bo dem; bi sua tai cho
 * @param len   con tro toi so byte hien co; bi giam di phan da lay
 * @param out   noi ghi dong (da NUL-terminate)
 * @param cap   suc chua cua `out`
 * @return true neu lay duoc mot dong.
 */
bool p4_link_take_line(char *buf, size_t *len, char *out, size_t cap);

#ifdef __cplusplus
}
#endif

#endif /* P4_CTX_LINK_H */
