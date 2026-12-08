/**
 * @file ultrasonic.h
 * @brief HC-SR04 tren TIM2_CH2 (PA0 TRIG, PA1 ECHO) — do khoang cach khong block.
 *
 * Vi cam bien co the CHUA duoc lap (xem PLAN-HARDWARE-INTEGRATION.md muc 2.1),
 * driver nay phai bao "khong co vat" thay vi treo chuong trinh: moi lan do deu
 * co timeout, het timeout thi tra `present = false`.
 *
 * Dung TIM2 input capture 2 canh (rising -> falling). TIM2 dem tu do voi
 * prescaler 191 nen moi count = 1 us voi clock timer 192 MHz.
 */
#ifndef ULTRASONIC_H
#define ULTRASONIC_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Khoang cach toi da con coi la "co xe tai cong" (cm). */
#ifndef US_PRESENT_CM
#define US_PRESENT_CM 150
#endif

/** Het thoi gian cho 1 lan do (ms). HC-SR04 toi da ~ 250 ms voi 4 m. */
#ifndef US_TIMEOUT_MS
#define US_TIMEOUT_MS 80
#endif

/** Ket qua mot lan do. */
typedef struct {
    bool present;     /**< true = co vat trong nguong US_PRESENT_CM */
    bool has_distance;/**< false = khong do duoc (timeout / chua lap cam bien) */
    int distance_cm;  /**< chi co nghia khi has_distance */
} us_result_t;

/** Bat dau do. Tra false neu dang do lan khac (khong chong lenh). */
bool us_start(void);

/**
 * Kiem tra ket qua. Goi tu vong lap chinh.
 * @return true neu vua co ket qua moi (ghi vao `out`).
 */
bool us_poll(us_result_t *out);

/** So lan do bi timeout tinh tu luc khoi dong — de phat hien cam bien hong. */
uint32_t us_timeout_count(void);

#ifdef __cplusplus
}
#endif

#endif /* ULTRASONIC_H */
