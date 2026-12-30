#ifndef POWER_KEY_H
#define POWER_KEY_H

#include <stdbool.h>
#include <stdint.h>

typedef enum {
    POWER_KEY_NONE = 0,
    POWER_KEY_BOOST = 1,
    POWER_KEY_MISSILE = 2,
    POWER_KEY_MIRROR = 3,
    POWER_KEY_RECENTER = 4
} power_key_event_t;

void power_key_init(uint32_t now_ms);
void power_key_poll(uint32_t now_ms);
void power_key_bootsel_sample(uint32_t now_ms,bool pressed);
/* Read once per frame. A complete burst between frames is reported once. */
bool power_key_firing(void);
power_key_event_t power_key_take_event(void);

#endif
