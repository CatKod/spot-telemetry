/**
 * @file servo.h
 * @brief Dieu khien servo thanh chan tren TIM3_CH1 (PC6, 50 Hz).
 *
 * TIM3 duoc cau hinh san: prescaler 191, period 19999 -> tick 1 us, chu ky
 * 20 ms (50 Hz).
 *
 * HIEU CHUAN — so do thuc te tren servo cua du an (2026-12-14):
 *     DONG:  700 us   (thanh chan dong kin)
 *     MO:   1600 us   (thanh chan mo du)
 *
 * Hai con so nay do truc tiep tren phan cung va xac nhan bang mat. Chung la
 * nguon su that, KHONG phai suy ra tu goc — xem giai thich dai trong phan
 * HIEU CHUAN ben duoi ve ly do goc do bang mat khong dung duoc lam goc thang do.
 *
 * Thang do goc (SERVO_PULSE_FOR_ANGLE) chi con la cong cu chan doan, khong dung
 * de tinh vi tri lam viec.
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
 * NGUON SU THAT LA XUNG, KHONG PHAI GOC.
 *
 * Ly do: hai lan do goc bang mat tren cung servo nay lech nhau 15-20 do
 * (1000 us -> 30 do, nhung 750 us -> 15 do; 1500 us -> 110 do). Goc uoc luong
 * bang mat khong du chinh xac de lam goc cua thang do. Con xung thi doc duoc
 * chinh xac tu thanh ghi, va vi tri thanh chan thi xac nhan duoc dut khoat
 * bang mat ("dong kin" / "mo du").
 *
 * Vi vay hai vi tri lam viec duoi day la SO DO XUNG, da xac nhan truc tiep
 * tren phan cung (2026-12-14):
 *
 *     700 us  ->  thanh chan DONG KIN
 *    1600 us  ->  thanh chan MO DU
 *
 * Doi so nay la doi vi tri lam viec. Khong suy ra tu goc, khong quy doi.
 */
#ifndef SERVO_PULSE_CLOSED_US
#define SERVO_PULSE_CLOSED_US 700
#endif

#ifndef SERVO_PULSE_OPEN_US
#define SERVO_PULSE_OPEN_US 1600
#endif

/*
 * Thang do goc DANH NGHIA — chi de chan doan (`servo_set_angle`), khong dung
 * de tinh vi tri lam viec.
 *
 * Hai moc nay do bang mat nen chi gan dung. Vi tri DONG/MO that o tren KHONG
 * di qua thang do nay, nen sai so cua no khong lam hong thanh chan.
 */
#define SERVO_NOMINAL_LO_PULSE_US 1000
#define SERVO_NOMINAL_LO_ANGLE_DEG 30
#define SERVO_NOMINAL_HI_PULSE_US 2000
#define SERVO_NOMINAL_HI_ANGLE_DEG 150

/*
 * Gioi han CUNG cua phan cung.
 *
 * Ngoai 500..2500 us la vung servo tieu chuan khong con hieu la lenh (mot so
 * loai con ep banh rang vao co cua -> ket cung, an dong stall, keu "tach tach"
 * trong khi truc khong nhuc nhich). Loi nay tung ton mot buoi debug vi o muc
 * thanh ghi moi thu deu dung 50 Hz — thu sai duy nhat la con so pulse.
 */
#define SERVO_HW_MIN_PULSE_US 500
#define SERVO_HW_MAX_PULSE_US 2500

/** Doi goc danh nghia (do) ra xung (us) — so nguyen, dung duoc ca trong #if. */
#define SERVO_PULSE_FOR_ANGLE(deg)                                            \
    (SERVO_NOMINAL_LO_PULSE_US +                                              \
     ((deg) - SERVO_NOMINAL_LO_ANGLE_DEG) *                                   \
         (SERVO_NOMINAL_HI_PULSE_US - SERVO_NOMINAL_LO_PULSE_US) /            \
         (SERVO_NOMINAL_HI_ANGLE_DEG - SERVO_NOMINAL_LO_ANGLE_DEG))

/*
 * Chan sai gia tri ngay luc bien dich.
 *
 * Xung ngoai dai servo hieu duoc khong lam no quay xa hon — no ep banh rang ty
 * vao co cua co khi, servo ket cung, an dong stall va keu "tach tach" trong khi
 * truc khong nhuc nhich. Loi nay tung ton mot buoi debug vi o muc thanh ghi moi
 * thu deu dung (PSC, ARR, CCR, GPIO AF deu chuan 50 Hz) — thu sai duy nhat la
 * con so pulse.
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
#if (SERVO_PULSE_OPEN_US < SERVO_PULSE_CLOSED_US)
#error "MO phai co xung lon hon DONG (chieu quay cua thanh chan)."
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
 * Quay servo den goc danh nghia bat ky (do) — CHI DE CHAN DOAN.
 *
 * Vi tri DONG/MO that dung truc tiep SERVO_PULSE_CLOSED_US / _OPEN_US, khong
 * di qua ham nay. Ham nay quy doi qua thang do goc danh nghia (do bang mat nen
 * chi gan dung) va tu kep vao dai 500..2500 us cua phan cung.
 *
 * Dung khi can thu mot goc bat ky tren ban trong luc hieu chuan. Khong dat hen
 * gio tu dong — servo giu goc nay cho den khi co lenh khac.
 *
 * @param degrees Goc danh nghia (ngoai dai phan cung bi kep ve mep).
 */
void servo_set_angle(uint32_t degrees);

#ifdef __cplusplus
}
#endif

#endif /* SERVO_H */
