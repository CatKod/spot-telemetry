/**
 * @file servo.c
 * @brief Servo thanh chan tren TIM3_CH1 — PWM, tu dong dong sau khi giu.
 *
 * Logic nghiep vu (khi nao mo/dong) nam o `gateway_core` ben ESP32-S3; file
 * nay chi nhan lenh va dieu khien xung. Viec tu dong dong sau `hold_ms` lam o
 * day de H7 tu bao ve phan cung neu mat lien lac voi S3.
 */

#include "servo.h"

#include "main.h"
#include "tim.h"

static bool s_open;
static bool s_hold_active;
static uint32_t s_open_at_ms;

void servo_init(void) {
    /*
     * Pulse da duoc HAL dat = 1500 us trong MX_TIM3_Init, nhung 1500 la vi tri
     * MO. Phai ghi lai 500 us truoc khi bat PWM de khong mo cua luc khoi dong.
     */
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, SERVO_PULSE_CLOSED_US);
    (void)HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
    s_open = false;
    s_hold_active = false;
    s_open_at_ms = 0;
}

void servo_open(uint32_t hold_ms) {
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, SERVO_PULSE_OPEN_US);
    s_open = true;
    if (hold_ms > 0u) {
        s_hold_active = true;
        s_open_at_ms = HAL_GetTick();
    } else {
        s_hold_active = false;
    }
}

void servo_close(void) {
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, SERVO_PULSE_CLOSED_US);
    s_open = false;
    s_hold_active = false;
}

bool servo_tick(void) {
    if (!s_open || !s_hold_active) {
        return false;
    }
    uint32_t elapsed = HAL_GetTick() - s_open_at_ms;
    /*
     * Dung phep tru khong dau: HAL_GetTick() tran sau ~49 ngay, va hieu so
     * van dung nho tinh chat modulo cua uint32_t.
     */
    if (elapsed < SERVO_HOLD_MS) {
        return false;
    }
    servo_close();
    return true;
}

bool servo_is_open(void) { return s_open; }
