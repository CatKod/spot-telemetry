/**
 * @file servo.h
 * @brief Dieu khien servo thanh chan tren TIM3_CH1 (PC6, 50 Hz).
 *
 * TIM3 duoc cau hinh san: prescaler 191, period 19999 -> tick 1 us, chu ky
 * 20 ms (50 Hz). Xung 500..2500 us tuong ung goc 0..180 do.
 */
#ifndef SERVO_H
#define SERVO_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Xung (us) cho thanh chan dong (0 do). */
#ifndef SERVO_PULSE_CLOSED_US
#define SERVO_PULSE_CLOSED_US 500u
#endif

/** Xung (us) cho thanh chan mo (90 do). */
#ifndef SERVO_PULSE_OPEN_US
#define SERVO_PULSE_OPEN_US 1500u
#endif

/** Thoi gian giu mo truoc khi tu dong dong lai (ms) — 0 = giu mai. */
#ifndef SERVO_HOLD_MS
#define SERVO_HOLD_MS 3000u
#endif

/** Khoi dong PWM va dua thanh chan ve vi tri dong. */
void servo_init(void);

/** Mo thanh chan; neu `hold_ms` > 0 thi hen gio tu dong. */
void servo_open(uint32_t hold_ms);

/** Dong thanh chan ngay lap tuc. */
void servo_close(void);

/**
 * Goi dinh ky tu vong lap chinh (>= 10 ms/lan).
 * @return true khi vua het han giu va thanh chan da dong lai.
 */
bool servo_tick(void);

/** True neu thanh chan dang mo. */
bool servo_is_open(void);

#ifdef __cplusplus
}
#endif

#endif /* SERVO_H */
