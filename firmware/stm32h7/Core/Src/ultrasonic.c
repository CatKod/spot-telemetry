/**
 * @file ultrasonic.c
 * @brief HC-SR04 tren TIM2_CH2 — do khoang cach khong block.
 *
 * Nguyen ly:
 *   1. Keo TRIG len 10 us roi xuong -> cam bien phat 8 xung 40 kHz.
 *   2. ECHO len cao trong suot thoi gian song di ve. Do rong xung ti le
 *      voi khoang cach: distance_cm = pulse_us / 58.
 *   3. TIM2 capture canh len va canh xuong, luu 2 moc dem.
 *
 * Vi TIM2 chay tu do voi Period 0xFFFFFFFF nen phai tu xu ly tran dem:
 * ca 2 moc capture la 32-bit nen hieu so (uint32_t) da tu dung (wrap-safe),
 * voi dieu kien thoi gian do < 2^32 us ~ 71 phut. Khong can bien dem tran.
 *
 * Khong block: `us_start` chi keo TRIG va ghi nhan thoi diem; `us_poll` chi
 * doc co HAL, khong cho. Toan bo phan "cho" nam trong vong lap cua ung dung.
 */

#include "ultrasonic.h"

#include "main.h"
#include "tim.h"

/* Moc dem cua canh len va canh xuong. */
static volatile uint32_t s_rise_ticks;
static volatile uint32_t s_fall_ticks;
static volatile bool s_have_rise;
static volatile bool s_have_fall;

/* Trang thai 1 lan do. */
static volatile bool s_busy;
static uint32_t s_start_ms;
static uint32_t s_timeouts;

void HAL_TIM_IC_CaptureCallback(TIM_HandleTypeDef *htim) {
    if (htim->Instance != TIM2 || htim->Channel != HAL_TIM_ACTIVE_CHANNEL_2) {
        return;
    }
    uint32_t captured = HAL_TIM_ReadCapturedValue(htim, TIM_CHANNEL_2);
    if (!s_have_rise) {
        s_rise_ticks = captured;
        s_have_rise = true;
        /*
         * Chuyen TIM2 sang bat canh xuong de do do rong xung.
         * Dung `__HAL_TIM_SET_CAPTUREPOLARITY` vi HAL khong co API doi
         * polarity khi dang chay.
         */
        __HAL_TIM_SET_CAPTUREPOLARITY(htim, TIM_CHANNEL_2, TIM_INPUTCHANNELPOLARITY_FALLING);
    } else {
        s_fall_ticks = captured;
        s_have_fall = true;
        /* Tra ve canh len cho lan do ke tiep. */
        __HAL_TIM_SET_CAPTUREPOLARITY(htim, TIM_CHANNEL_2, TIM_INPUTCHANNELPOLARITY_RISING);
    }
}

static void trigger_pulse(void) {
    HAL_GPIO_WritePin(US_TRIG_GPIO_Port, US_TRIG_Pin, GPIO_PIN_SET);
    /*
     * 10 us la toi thieu cua HC-SR04. Delay bang vong lap dem: khong dung
     * HAL_Delay vi no can SysTick va se nhay theo tick 1 ms (qua dai).
     * Voi clock 192 MHz, 1 vong lap ~ vai ns; 400 vong ~ >10 us an toan.
     */
    for (volatile int i = 0; i < 400; i++) {
        __NOP();
    }
    HAL_GPIO_WritePin(US_TRIG_GPIO_Port, US_TRIG_Pin, GPIO_PIN_RESET);
}

bool us_start(void) {
    if (s_busy) {
        return false;
    }
    s_have_rise = false;
    s_have_fall = false;
    s_start_ms = HAL_GetTick();
    s_busy = true;

    /* Dam bao capture dang bat canh len truoc khi phat xung. */
    __HAL_TIM_SET_CAPTUREPOLARITY(&htim2, TIM_CHANNEL_2, TIM_INPUTCHANNELPOLARITY_RISING);
    if (HAL_TIM_IC_Start_IT(&htim2, TIM_CHANNEL_2) != HAL_OK) {
        s_busy = false;
        return false;
    }

    trigger_pulse();
    return true;
}

bool us_poll(us_result_t *out) {
    if (out == NULL) {
        return false;
    }
    if (!s_busy) {
        return false;
    }

    if (s_have_rise && s_have_fall) {
        uint32_t width = s_fall_ticks - s_rise_ticks; /* wrap-safe */
        HAL_TIM_IC_Stop_IT(&htim2, TIM_CHANNEL_2);
        s_busy = false;

        /*
         * 1 count = 1 us (prescaler 191 -> 192 MHz / 192 = 1 MHz).
         * Am thanh di va ve nen chia 58 de ra cm.
         */
        uint32_t cm = width / 58u;
        out->has_distance = true;
        out->distance_cm = (int)cm;
        out->present = (cm > 0u && cm <= (uint32_t)US_PRESENT_CM);
        return true;
    }

    if ((HAL_GetTick() - s_start_ms) > US_TIMEOUT_MS) {
        HAL_TIM_IC_Stop_IT(&htim2, TIM_CHANNEL_2);
        s_busy = false;
        s_timeouts++;

        /*
         * Khong co ECHO -> coi nhu khong co vat. Day la duong chay binh
         * thuong khi HC-SR04 chua duoc lap, khong phai loi.
         */
        out->has_distance = false;
        out->distance_cm = 0;
        out->present = false;
        return true;
    }

    return false;
}

uint32_t us_timeout_count(void) { return s_timeouts; }
