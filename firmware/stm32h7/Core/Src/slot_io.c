/**
 * @file slot_io.c
 * @brief Doc 10 cam bien IR — lop port HAL.
 *
 * Khong chua logic nghiep vu: chi chuyen muc GPIO thanh `parking_state_t`.
 * Toan bo tinh toan (dem o trong, so sanh, mask) nam trong `parking_core.c`.
 */

#include "slot_io.h"

#include "main.h"

/*
 * Thu tu o 1..10 phai khop voi `parking_core` (index 0 = o 1).
 *
 * Hai bang duoi day duoc giu rieng (port/pin) thay vi mot mang struct co
 * `GPIO_TypeDef *` de `slot_io_pin` khong keo kieu HAL vao header.
 */
static GPIO_TypeDef *const slot_port[PARKING_SLOT_COUNT] = {
    GPIOG, /* o1  PG14 */
    GPIOG, /* o2  PG12 */
    GPIOG, /* o3  PG10 */
    GPIOD, /* o4  PD7  */
    GPIOD, /* o5  PD5  */
    GPIOG, /* o6  PG15 */
    GPIOG, /* o7  PG13 */
    GPIOG, /* o8  PG11 */
    GPIOG, /* o9  PG9  */
    GPIOD, /* o10 PD6  */
};

static const uint16_t slot_pin_num[PARKING_SLOT_COUNT] = {
    GPIO_PIN_14, /* o1  */
    GPIO_PIN_12, /* o2  */
    GPIO_PIN_10, /* o3  */
    GPIO_PIN_7,  /* o4  */
    GPIO_PIN_5,  /* o5  */
    GPIO_PIN_15, /* o6  */
    GPIO_PIN_13, /* o7  */
    GPIO_PIN_11, /* o8  */
    GPIO_PIN_9,  /* o9  */
    GPIO_PIN_6,  /* o10 */
};

void slot_io_read(parking_state_t *state) {
    if (state == NULL) {
        return;
    }
    for (int i = 0; i < PARKING_SLOT_COUNT; i++) {
        GPIO_PinState level = HAL_GPIO_ReadPin(slot_port[i], slot_pin_num[i]);
#if SLOT_IO_ACTIVE_LOW
        state->occupied[i] = (level == GPIO_PIN_RESET);
#else
        state->occupied[i] = (level == GPIO_PIN_SET);
#endif
    }
}

void slot_io_mask(char *out, size_t out_len) {
    parking_state_t state;
    slot_io_read(&state);
    parking_to_mask(&state, out, out_len);
}

bool slot_io_pin(int slot, slot_pin_t *out) {
    if (out == NULL || slot < 1 || slot > PARKING_SLOT_COUNT) {
        return false;
    }
    int idx = slot - 1;
    out->port = (void *)slot_port[idx];
    out->pin = slot_pin_num[idx];
    return true;
}
