/**
 * @file parking_core.c
 * @brief Logic nghiep vu 10 o do — portable C, KHONG phu thuoc HAL STM32.
 */

#include "parking_core.h"

#include <string.h>

void parking_init(parking_state_t *state) {
    if (state == NULL) {
        return;
    }
    memset(state->occupied, 0, sizeof(state->occupied));
}

bool parking_update_from_mask(parking_state_t *state, const char *mask) {
    if (state == NULL || mask == NULL) {
        return false;
    }
    /* Mask phai dung 10 ky tu '0'/'1'. */
    if (strlen(mask) != (size_t)PARKING_SLOT_COUNT) {
        return false;
    }
    for (size_t i = 0; i < (size_t)PARKING_SLOT_COUNT; i++) {
        if (mask[i] != '0' && mask[i] != '1') {
            return false;
        }
    }

    for (size_t i = 0; i < (size_t)PARKING_SLOT_COUNT; i++) {
        state->occupied[i] = (mask[i] == '1');
    }
    return true;
}

int parking_free_count(const parking_state_t *state) {
    if (state == NULL) {
        return 0;
    }
    int free_count = 0;
    for (size_t i = 0; i < (size_t)PARKING_SLOT_COUNT; i++) {
        if (!state->occupied[i]) {
            free_count++;
        }
    }
    return free_count;
}

bool parking_is_full(const parking_state_t *state) {
    return parking_free_count(state) == 0;
}

void parking_to_mask(const parking_state_t *state, char *out, size_t out_len) {
    if (out == NULL || out_len == 0) {
        return;
    }
    if (state == NULL) {
        out[0] = '\0';
        return;
    }

    size_t limit = (size_t)PARKING_SLOT_COUNT;
    if (out_len - 1 < limit) {
        limit = out_len - 1;
    }
    for (size_t i = 0; i < limit; i++) {
        out[i] = state->occupied[i] ? '1' : '0';
    }
    out[limit] = '\0';
}

bool parking_equal(const parking_state_t *a, const parking_state_t *b) {
    if (a == NULL || b == NULL) {
        return a == b;
    }
    return memcmp(a->occupied, b->occupied, sizeof(a->occupied)) == 0;
}

int parking_occupied_list(const parking_state_t *state, uint8_t *out, size_t max_out) {
    if (state == NULL || out == NULL) {
        return 0;
    }
    size_t count = 0;
    for (size_t i = 0; i < (size_t)PARKING_SLOT_COUNT; i++) {
        if (!state->occupied[i]) {
            continue;
        }
        if (count >= max_out) {
            break;
        }
        out[count++] = (uint8_t)(i + 1); /* so o 1..10 */
    }
    return (int)count;
}
