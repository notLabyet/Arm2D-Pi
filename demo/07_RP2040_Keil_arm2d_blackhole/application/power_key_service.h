/* SPDX-License-Identifier: Apache-2.0 */
#ifndef POWER_KEY_SERVICE_H
#define POWER_KEY_SERVICE_H
#include <stdbool.h>
#include <stdint.h>

/* Temporarily keep long holds available to the demo. Set to 1 to restore shutdown. */
#ifndef POWER_KEY_OFF_ENABLE
#   define POWER_KEY_OFF_ENABLE 0
#endif
#define POWER_KEY_OFF_HOLD_MS 3000u
typedef struct power_key_snapshot_t {
    bool pressed;
    uint16_t hold_ms;
    uint16_t last_hold_ms;
    uint32_t release_sequence;
} power_key_snapshot_t;

/* Sole owner of GPIO9 (active low) and GPIO2 (power hold). Call from main.
 * UI consumes the cache only; the startup hold is never a UI press. */
void power_key_poll(uint32_t now_ms);
power_key_snapshot_t power_key_get_snapshot(void);
bool power_key_is_powering_off(void);
#endif
