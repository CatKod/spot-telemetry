/**
 * @file servo.h
 * @brief Dieu khien servo thanh chan tren TIM3_CH1 (PC6, 50 Hz).
 *
 * TIM3 duoc cau hinh san: prescaler 191, period 19999 -> tick 1 us, chu ky
 * 20 ms (50 Hz).
 *
 * HIEU CHUAN — so do thuc te tren servo cua du an (2026-12-14):
 *     1000 us ->  30 do
 *     2000 us -> 150 do
 *   => 120 do / 1000 us  =>  0.12 do/us  =>  8.333 us moi do
 *
 * Hai moc 1000/2000 us la so DO DUOC tren servo nay, khong phai suy dien. Moi
 * goc khac duoc ngoai suy tuyen tinh tu hai moc do qua SERVO_PULSE_FOR_ANGLE():
 *     0 do  -> 1000 - 30*8.333 =  750 us
 *    90 do  -> 1000 + 60*8.333 = 1500 us
 *
 * Vi vay 0 do nam NGOAI dai 1000..2000 us. Do la chu y: goc 0 cua thang do nay
 * la mot mep hanh trinh, khong phai "mep an toan" cua dai xung chuan. Xem
 * SERVO_HW_MIN_PULSE_US ben duoi de biet gioi han cung.
 *
 * Voi thanh chan, 90 do du de mo: dat DONG = 0 do, MO = 90 do (xem
 * SERVO_ANGLE_CLOSED_DEG / SERVO_ANGLE_OPEN_DEG). Neu can chinh vi tri, doi hai
 * so do — khong phai dong vao con so microsecond nao.
 *
 * NGUON: servo phai lay 5V tu nguon ngoai (>= 2A, co tu 470..1000 uF sat chan
 *   servo) va noi chung GND voi STM32H7. Xem docs/pinout-diagram.md.
 */
#ifndef SERVO_H
#define SERVO_H

#include <stdbool.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

/*
 * ==================== HIEU CHUAN SERVO ====================
 *
 * So do tren servo that (2026-12-14): 1000 us -> 30 do, 2000 us -> 150 do.
 *   => 1000 us / 120 do  <=>  8 us moi do
 *
 * Hai so nay la ANCHOR — da do bang tay tren servo nay, khong duoc suy dien lai.
 * Moi goc khac deu ngoai suy tu chung, ke ca 0 do (750 us) nam ngoai dai do.
 *
 * Doi so do nay neu thay servo: giu 1000 us (muc thap nhat) va 2000 us (muc
 * cao nhat) da do duoc, roi suy ra so do tuong ung.
 *
 * Dung so NGUYEN co y: preprocessor #if ben duoi khong tinh duoc so thuc, nen
 * moi thu phai la so nguyen de kiem tra luc bien dich van hoat dong.
 */
#define SERVO_MIN_PULSE_US 1000 /* ANCHOR do duoc — ung voi ANGLE_AT_MIN */
#define SERVO_MAX_PULSE_US 2000 /* ANCHOR do duoc — ung voi ANGLE_AT_MAX */
#define SERVO_ANGLE_AT_MIN 30   /* Goc servo tra ve khi xung = 1000 us */
#define SERVO_ANGLE_AT_MAX 150  /* Goc servo tra ve khi xung = 2000 us */

/*
 * Gioi han CUNG cua phan cung — khac voi dai do o tren.
 *
 * Ngoai 500..2500 us la vung servo tieu chuan khong con hieu la lenh (mot so
 * loai con ep banh rang vao co cua -> ket cung, an dong stall). 0 do = 750 us
 * va 90 do = 1500 us deu nam trong dai nay nen an toan.
 *
 * Dung khi thay servo khac dai hanh trinh: neu hieu chuan moi day pulse ra
 * ngoai 500..2500 thi #error ben duoi chan ngay — dung de no ra toi phan cung.
 */
#define SERVO_HW_MIN_PULSE_US 500
#define SERVO_HW_MAX_PULSE_US 2500

/**
 * Goc (do) cho thanh chan DONG — 0 do = 750 us (ngoai suy tu anchor o tren).
 * Doi so nay de chinh vi tri dong, khong phai dong vao microsecond.
 */
#ifndef SERVO_ANGLE_CLOSED_DEG
#define SERVO_ANGLE_CLOSED_DEG 0
#endif

/**
 * Goc (do) cho thanh chan MO — 90 do = 1500 us.
 *
 * 90 do la du de mo thanh chan, va con cach moc do duoc 150 do (2000 us) mot
 * khoang rong 500 us, nen khong bao gio cham vao vung sat mep tren.
 */
#ifndef SERVO_ANGLE_OPEN_DEG
#define SERVO_ANGLE_OPEN_DEG 90
#endif

/** Doi goc (do) ra do rong xung (us) — so nguyen, dung duoc ca trong #if. */
#define SERVO_PULSE_FOR_ANGLE(deg)                                            \
    (SERVO_MIN_PULSE_US +                                                     \
     ((deg) - SERVO_ANGLE_AT_MIN) *                                           \
         (SERVO_MAX_PULSE_US - SERVO_MIN_PULSE_US) /                          \
         (SERVO_ANGLE_AT_MAX - SERVO_ANGLE_AT_MIN))

/** Xung (us) tuong ung vi tri DONG — tinh san luc bien dich (0 do = 750 us). */
#define SERVO_PULSE_CLOSED_US SERVO_PULSE_FOR_ANGLE(SERVO_ANGLE_CLOSED_DEG)
/** Xung (us) tuong ung vi tri MO — tinh san luc bien dich (90 do = 1500 us). */
#define SERVO_PULSE_OPEN_US SERVO_PULSE_FOR_ANGLE(SERVO_ANGLE_OPEN_DEG)

/*
 * Dai lam viec ma `servo_set_angle()` chap nhan.
 *
 * La HOP cua dai do duoc (30..150) va hai vi tri DONG/MO, vi DONG = 0 do nam
 * duoi 30 do. Tinh san o day bang #if de than ham khong con nhanh re nhanh.
 * Khong kem phu dinh: #if khong tinh duoc dieu kien "nho hon" cua macro khac.
 */
#if (SERVO_ANGLE_CLOSED_DEG) < (SERVO_ANGLE_AT_MIN)
#define SERVO_SAFE_MIN_DEG SERVO_ANGLE_CLOSED_DEG
#else
#define SERVO_SAFE_MIN_DEG SERVO_ANGLE_AT_MIN
#endif

#if (SERVO_ANGLE_OPEN_DEG) > (SERVO_ANGLE_AT_MAX)
#define SERVO_SAFE_MAX_DEG SERVO_ANGLE_OPEN_DEG
#else
#define SERVO_SAFE_MAX_DEG SERVO_ANGLE_AT_MAX
#endif

/*
 * Chan sai gia tri ngay luc bien dich.
 *
 * Xung ngoai dai servo hieu duoc khong lam no quay xa hon — no ep banh rang ty
 * vao co cua co khi, servo ket cung, an dong stall va keu "tach tach" trong khi
 * truc khong nhuc nhich. Loi nay tung ton mot buoi debug vi o muc thanh ghi moi
 * thu deu dung (PSC, ARR, CCR, GPIO AF deu chuan 50 Hz) — thu sai duy nhat la
 * con so pulse.
 *
 * Kiem tra theo gioi han CUNG 500..2500 us, khong theo dai do 1000..2000:
 * 0 do = 750 us nam ngoai dai do nhung van trong dai phan cung hieu duoc.
 */
#if (SERVO_PULSE_CLOSED_US < SERVO_HW_MIN_PULSE_US) ||                        \
    (SERVO_PULSE_CLOSED_US > SERVO_HW_MAX_PULSE_US)
#error "Vi tri DONG phai trong dai phan cung 500..2500 us."
#endif
#if (SERVO_PULSE_OPEN_US < SERVO_HW_MIN_PULSE_US) ||                           \
    (SERVO_PULSE_OPEN_US > SERVO_HW_MAX_PULSE_US)
#error "Vi tri MO phai trong dai phan cung 500..2500 us."
#endif
#if (SERVO_PULSE_OPEN_US == SERVO_PULSE_CLOSED_US)
#error "MO va DONG phai khac nhau, neu khong thanh chan khong bao gio nhuc nhich."
#endif
#if (SERVO_ANGLE_OPEN_DEG <= SERVO_ANGLE_CLOSED_DEG)
#error "Goc MO phai lon hon goc DONG (chieu quay cua thanh chan)."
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

/**
 * Quay servo den goc bat ky (do), tu dong kep vao dai lam viec.
 *
 * Dai lam viec la hop cua dai do duoc (30..150) va hai vi tri DONG/MO — hien
 * tai la 0..150, vi DONG = 0 do nam duoi 30 do. Xem servo.h phan HIEU CHUAN.
 *
 * Dung khi can chinh vi tri lap dat (vi du thanh chan can 20 do moi dong kin),
 * hoac khi hieu chuan servo moi. Khong dat hen gio tu dong — servo giu goc nay
 * cho den khi co lenh khac.
 *
 * @param degrees Goc trong dai lam viec (ngoai dai bi kep ve mep).
 */
void servo_set_angle(uint32_t degrees);

#ifdef __cplusplus
}
#endif

#endif /* SERVO_H */
