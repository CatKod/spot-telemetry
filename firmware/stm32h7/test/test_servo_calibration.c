/*
 * Kiem tra hieu chuan servo luc bien dich, chay tren may tinh (khong can board).
 *
 * Muc dich: bat loi so hoc va loi gia tri TRUOC khi nap xuong board. Mot con so
 * pulse sai khong lam servo quay sai — no ep banh rang vao co cua co khi va lam
 * servo ket cung, va trieu chung do de bi quy oan cho PWM/GPIO.
 *
 * Hai vi tri lam viec la SO DO XUNG (700/1600 us), khong suy ra tu goc. Thang do
 * goc chi con la cong cu chan doan nen duoc kiem tra rieng, khong duoc dung de
 * tinh vi tri lam viec.
 */
#include <stdio.h>

#include "servo.h"

static int s_fail;

static void check(const char *what, long got, long want) {
    if (got != want) {
        printf("FAIL %-34s got %ld, want %ld\n", what, got, want);
        s_fail = 1;
    } else {
        printf("ok   %-34s %ld\n", what, got);
    }
}

int main(void) {
    /*
     * Nguon su that: hai vi tri lam viec DO TRUC TIEP tren phan cung (2026-12-14)
     * va xac nhan bang mat. Khong duoc suy dien lai tu goc.
     */
    check("DONG -> us (do tren board)", SERVO_PULSE_CLOSED_US, 700);
    check("MO   -> us (do tren board)", SERVO_PULSE_OPEN_US, 1600);

    /* Hai vi tri phai khac nhau va dung chieu: MO co xung lon hon DONG. */
    if (SERVO_PULSE_OPEN_US == SERVO_PULSE_CLOSED_US) {
        printf("FAIL MO va DONG trung xung — thanh chan khong nhuc nhich\n");
        s_fail = 1;
    } else if (SERVO_PULSE_OPEN_US < SERVO_PULSE_CLOSED_US) {
        printf("FAIL MO nho hon DONG — sai chieu quay\n");
        s_fail = 1;
    } else {
        printf("ok   MO > DONG (dung chieu quay)\n");
    }

    /*
     * Hanh trinh thuc te giua hai vi tri. 900 us la so do duoc, khong phai hang
     * so cua servo tieu chuan — dung de phat hien mot lan sua nham lam hep
     * hanh trinh ma khong ai thay.
     */
    check("hanh trinh thuc te (us)", SERVO_PULSE_OPEN_US - SERVO_PULSE_CLOSED_US,
          900);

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

    /*
     * Thang do goc danh nghia — chi de chan doan. Hai moc do bang mat nen chi can
     * tu nhat quan va don dieu, khong dung de doi chieu voi vi tri lam viec.
     */
    check("goc danh nghia 30 do -> us", SERVO_PULSE_FOR_ANGLE(30),
          SERVO_NOMINAL_LO_PULSE_US);
    check("goc danh nghia 150 do -> us", SERVO_PULSE_FOR_ANGLE(150),
          SERVO_NOMINAL_HI_PULSE_US);
    if (SERVO_PULSE_FOR_ANGLE(90) <= SERVO_PULSE_FOR_ANGLE(30)) {
        printf("FAIL thang do goc khong don dieu\n");
        s_fail = 1;
    } else {
        printf("ok   thang do goc don dieu tang\n");
    }

    printf(s_fail ? "\nFAILED\n" : "\nPASS\n");
    return s_fail;
}
