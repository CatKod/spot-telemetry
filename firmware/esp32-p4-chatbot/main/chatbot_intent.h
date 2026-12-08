/**
 * @file chatbot_intent.h
 * @brief Tang hieu cau hoi tieng Viet cua nguoi dung — portable C.
 *
 * Thay cho LLM: khong co runtime LLM nao chay duoc tren ESP32-P4 rev 1.0 voi
 * ESP-IDF v5.5 (xem .work/research-p4-runtime.md). Voi ~8 intent co dinh cua
 * mot bai do xe, tang luat cho ket qua chinh xac hon va khong bao gio bia ra
 * thong tin khong co.
 *
 * Cach hoat dong:
 *   1. Chuan hoa cau hoi: bo dau tieng Viet, viet thuong, gop khoang trang.
 *   2. Khop theo tu khoa + thu tu uu tien (intent cu the truoc, chung sau).
 *   3. Trich xuat tham so: bien so (vd 51A12345), ma the RFID.
 *
 * Ca ham deu thuan, khong cap phat bo nho, test duoc tren host.
 */
#ifndef CHATBOT_INTENT_H
#define CHATBOT_INTENT_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define CHAT_MAX_TEXT 128
#define CHAT_MAX_PLATE 20
#define CHAT_MAX_CARD 24

/** Y dinh chatbot nhan dien duoc. */
typedef enum {
    CHAT_INTENT_UNKNOWN = 0,
    CHAT_INTENT_GREETING,      /**< chao hoi */
    CHAT_INTENT_FREE_SLOTS,    /**< con bao nhieu cho trong */
    CHAT_INTENT_SLOT_MAP,      /**< o nao dang trong / o nao co xe */
    CHAT_INTENT_FIND_CAR,      /**< xe cua toi o dau (kem bien so) */
    CHAT_INTENT_CHECK_CARD,    /**< the nay con han khong (kem ma the) */
    CHAT_INTENT_FEE,           /**< phi gui xe */
    CHAT_INTENT_GATE_STATUS,   /**< cong dang mo hay dong */
    CHAT_INTENT_OPEN_GATE,     /**< yeu cau mo cong (luon tu choi) */
    CHAT_INTENT_HELP,          /**< hoi chatbot lam duoc gi */
    CHAT_INTENT_GOODBYE,       /**< tam biet */
} chat_intent_t;

/** Ket qua phan tich mot cau hoi. */
typedef struct {
    chat_intent_t intent;
    char plate[CHAT_MAX_PLATE]; /**< bien so trich duoc, rong neu khong co */
    char card[CHAT_MAX_CARD];   /**< ma the trich duoc, rong neu khong co */
} chat_query_t;

/**
 * Chuan hoa cau tieng Viet: bo dau, viet thuong, gop khoang trang.
 *
 * @param in        Chuoi UTF-8 nguon.
 * @param out       Buffer dich (null terminated).
 * @param out_len   Kich thuoc buffer.
 * @return true neu ghi duoc (ke ca chuoi rong).
 */
bool chat_normalize(const char *in, char *out, size_t out_len);

/**
 * Phan tich cau hoi thanh y dinh + tham so.
 *
 * @param text  Cau hoi cua nguoi dung (UTF-8, co dau hoac khong dau).
 * @param out   Ket qua. Luon duoc ghi (UNKNOWN neu khong khop).
 */
void chat_parse_query(const char *text, chat_query_t *out);

/** Ten intent de log / debug. */
const char *chat_intent_name(chat_intent_t intent);

#ifdef __cplusplus
}
#endif

#endif /* CHATBOT_INTENT_H */
