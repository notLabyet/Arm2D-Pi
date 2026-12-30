/* SPDX-License-Identifier: Apache-2.0 */
#ifndef POWER_KEY_SERVICE_H
#define POWER_KEY_SERVICE_H
#include <stdbool.h>
#include <stdint.h>

#define POWER_KEY_OFF_HINT_MS 5000u
#define POWER_KEY_OFF_HOLD_MS 8000u

typedef struct power_key_snapshot_t {
    bool pressed;
    uint16_t hold_ms;
    uint16_t last_hold_ms;
    uint32_t release_sequence;
    /* Zero while inactive. Counts from 5000 to 8000, then waits for release. */
    uint16_t shutdown_ms;
} power_key_snapshot_t;

/* GP9 is active low. Set the GP2 latch before all slow startup tasks. */
void power_key_init(void);
void power_key_poll(uint32_t now_ms);
power_key_snapshot_t power_key_get_snapshot(void);
#endif
