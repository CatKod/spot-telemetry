/*
 * Kiem tra hieu chuan servo luc bien dich, chay tren may tinh (khong can board).
 *
 * Muc dich: bat loi so hoc trong cong thuc ngoai suy TRUOC khi nap xuong board.
 * Mot con so pulse sai khong lam servo quay sai — no ep banh rang vao co cua co
 * khi va lam servo ket cung, va trieu chung do de bi quy oan cho PWM/GPIO.
 */
#include <stdio.h>

#include "servo.h"

static int s_fail;

static void check(const char *what, long got, long want) {
    if (got != want) {
        printf("FAIL %-28s got %ld, want %ld\n", what, got, want);
        s_fail = 1;
    } else {
        printf("ok   %-28s %ld\n", what, got);
    }
}

int main(void) {
    /* Hai moc DO DUOC tren servo that — khong duoc suy dien lai. */
    check("1000 us -> 30 do", SERVO_PULSE_FOR_ANGLE(30), 1000);
    check("2000 us -> 150 do", SERVO_PULSE_FOR_ANGLE(150), 2000);

    /* Hai vi tri lam viec cua thanh chan. */
    check("DONG 0 do -> us", SERVO_PULSE_CLOSED_US, 750);
    check("MO  90 do -> us", SERVO_PULSE_OPEN_US, 1500);

    /* Ngoai suy phai don dieu: moi do them 8.333 us. */
    check("90 - 0 do chenh lech", SERVO_PULSE_OPEN_US - SERVO_PULSE_CLOSED_US, 750);
    check("safe_min = DONG", SERVO_SAFE_MIN_DEG, SERVO_ANGLE_CLOSED_DEG);
    check("safe_max = 150", SERVO_SAFE_MAX_DEG, 150);

    /* Hai vi tri phai nam trong dai phan cung hieu duoc. */
    if (SERVO_PULSE_CLOSED_US < SERVO_HW_MIN_PULSE_US ||
        SERVO_PULSE_CLOSED_US > SERVO_HW_MAX_PULSE_US ||
        SERVO_PULSE_OPEN_US < SERVO_HW_MIN_PULSE_US ||
        SERVO_PULSE_OPEN_US > SERVO_HW_MAX_PULSE_US) {
        printf("FAIL xung ra ngoai dai phan cung %d..%d us\n", SERVO_HW_MIN_PULSE_US,
               SERVO_HW_MAX_PULSE_US);
        s_fail = 1;
    } else {
        printf("ok   ca hai vi tri trong dai phan cung\n");
    }

    printf(s_fail ? "\nFAILED\n" : "\nPASS\n");
    return s_fail;
}
