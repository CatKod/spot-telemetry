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
     * Quy doi goc DANH NGHIA ra xung, roi kep vao dai phan cung 500..2500 us.
     *
     * Kep theo gioi han phan cung chu khong theo "dai do duoc 30..150": thang do
     * goc o day chi la cong cu chan doan (do bang mat, chi gan dung), nen go cua
     * no khong phai go cua phan cung. Cai chan phai ton trong la 500..2500 us —
     * ngoai dai do servo ep banh rang vao co cua, ket cung va an dong stall.
     *
     * Vi tri DONG/MO that KHONG di qua ham nay (xem servo_init/open/close), nen
     * sai so cua thang do nay khong lam hong thanh chan.
     */
    int32_t pulse = SERVO_PULSE_FOR_ANGLE((int32_t)degrees);
    if (pulse < SERVO_HW_MIN_PULSE_US) {
        pulse = SERVO_HW_MIN_PULSE_US;
    } else if (pulse > SERVO_HW_MAX_PULSE_US) {
        pulse = SERVO_HW_MAX_PULSE_US;
    }
    set_pulse_both((uint32_t)pulse);
    /* Goc tuong minh khong phai DONG/MO — khong hen gio tu dong. */
    s_open = false;
    s_hold_active = false;
}
