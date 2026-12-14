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

/*
 * Ghi cung mot do rong xung ra CA HAI kenh PWM.
 *
 * PC6 (TIM3_CH1) la chan chinh theo docs/pinout-diagram.md, con PA15
 * (TIM2_CH1) la du phong. Xuat song song khong ton gi them (hai timer da chay
 * san) va bien vice "chan nao hong" thanh chuyen cam day, khong phai sua code:
 * cam servo vao chan nao cung thay xung.
 *
 * Chan chua cam gi thi khong ai do — xung 50 Hz tren mot chan GPIO de trong la
 * vo hai.
 */
static void set_pulse_both(uint32_t pulse_us) {
    __HAL_TIM_SET_COMPARE(&htim3, TIM_CHANNEL_1, pulse_us);
    __HAL_TIM_SET_COMPARE(&htim2, TIM_CHANNEL_1, pulse_us);
}

void servo_init(void) {
    /*
     * MX_TIM3_Init()/MX_TIM2_Init() dat Pulse = 1000 us san. Van ghi lai tuong
     * minh o day de doc code la thay ro trang thai khoi dong, va de gia tri nay
     * la nguon su that duy nhat (khong phu thuoc tab CubeMX con dung hay khong).
     */
    set_pulse_both(SERVO_PULSE_CLOSED_US);
    (void)HAL_TIM_PWM_Start(&htim3, TIM_CHANNEL_1);
    (void)HAL_TIM_PWM_Start(&htim2, TIM_CHANNEL_1);
    s_open = false;
    s_hold_active = false;
    s_open_at_ms = 0;
}

void servo_open(uint32_t hold_ms) {
    set_pulse_both(SERVO_PULSE_OPEN_US);
    s_open = true;
    if (hold_ms > 0u) {
        s_hold_active = true;
        s_open_at_ms = HAL_GetTick();
    } else {
        s_hold_active = false;
    }
}

void servo_close(void) {
    set_pulse_both(SERVO_PULSE_CLOSED_US);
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

void servo_set_angle(uint32_t degrees) {
    /*
     * Kep goc vao dai lam viec (SERVO_SAFE_MIN_DEG..SERVO_SAFE_MAX_DEG).
     *
     * Dai nay la hop cua dai do duoc (30..150) va hai vi tri lam viec DONG/MO:
     * 0 do (750 us) nam duoi 30 do, nen chi kep theo 30..150 se am tham day
     * lenh "ve 0 do" thanh 30 do — servo dung sai cho, kho hieu vi khong co loi
     * nao bao. Xem servo.h phan HIEU CHUAN.
     */
    if (degrees < (uint32_t)SERVO_SAFE_MIN_DEG) {
        degrees = (uint32_t)SERVO_SAFE_MIN_DEG;
    } else if (degrees > (uint32_t)SERVO_SAFE_MAX_DEG) {
        degrees = (uint32_t)SERVO_SAFE_MAX_DEG;
    }
    set_pulse_both(SERVO_PULSE_FOR_ANGLE(degrees));
    /* Goc tuong minh khong phai DONG/MO — khong hen gio tu dong. */
    s_open = false;
    s_hold_active = false;
}
