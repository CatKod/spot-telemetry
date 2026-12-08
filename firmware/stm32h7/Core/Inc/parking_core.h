/**
 * @file parking_core.h
 * @brief Logic nghiep vu 10 o do — portable C, KHONG phu thuoc HAL STM32.
 *
 * Tach sach de co the chay test tren host (xem `test/`). Adapter HAL nam o
 * `port/` va chi lam viec I/O, khong chua logic.
 *
 * Contract tham chieu: contracts/uart-protocol/h7-to-s3.schema.json
 */
#ifndef PARKING_CORE_H
#define PARKING_CORE_H

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define PARKING_SLOT_COUNT 10

/**
 * Trang thai 10 o do. `occupied[i]` = TRUE neu o i+1 co xe.
 */
typedef struct {
    bool occupied[PARKING_SLOT_COUNT];
} parking_state_t;

/** Khoi tao — tat ca o trong. */
void parking_init(parking_state_t *state);

/**
 * Cap nhat tu mask 10 ky tu '0'/'1' (index 0 = o 1, '1' = co xe).
 *
 * @return true neu mask hop le (dung 10 ky tu), false neu sai -> state giu nguyen.
 */
bool parking_update_from_mask(parking_state_t *state, const char *mask);

/** So o trong. */
int parking_free_count(const parking_state_t *state);

/** True khi ba da day (0 o trong). */
bool parking_is_full(const parking_state_t *state);

/**
 * Sinh bitstring 10 ky tu tu state. `out` phai co it nhat 11 byte
 * (10 ky tu + null terminator).
 */
void parking_to_mask(const parking_state_t *state, char *out, size_t out_len);

/** So sanh 2 trang thai o (dung cho phat hien thay doi). */
bool parking_equal(const parking_state_t *a, const parking_state_t *b);

/**
 * So o dang co xe, tach ra thanh mang (dung cho frame `ctx` gui sang P4).
 * @return so phan tu da ghi vao `out` (<= max_out).
 */
int parking_occupied_list(const parking_state_t *state, uint8_t *out, size_t max_out);

#ifdef __cplusplus
}
#endif

#endif /* PARKING_CORE_H */
