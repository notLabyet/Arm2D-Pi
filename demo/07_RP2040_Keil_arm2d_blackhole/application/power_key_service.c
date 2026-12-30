/* Board power latch and debounced UI input. SPDX-License-Identifier: Apache-2.0 */
#include "power_key_service.h"
#include "hardware/gpio.h"

#define POWER_KEEP_PIN 2
#define POWER_KEY_PIN 9
#define DEBOUNCE_MS 20u

typedef enum {
    COLD_START, WAIT_BOOT_RELEASE, LATCHED, WAIT_OFF_RELEASE, EXTERNAL_POWER
} power_state_t;

static power_state_t s_state;
static uint32_t s_changed_at, s_pressed_at;
static bool s_raw_pressed;
static power_key_snapshot_t s_key;

power_key_snapshot_t power_key_get_snapshot(void)
{
    return s_key;
}

void power_key_init(void)
{
    if (s_state != COLD_START) {
        return;
    }
    /* Preload the output latch before enabling its driver. */
    gpio_init(POWER_KEEP_PIN);
    gpio_put(POWER_KEEP_PIN, 1);
    gpio_set_dir(POWER_KEEP_PIN, GPIO_OUT);
    gpio_init(POWER_KEY_PIN);
    gpio_set_dir(POWER_KEY_PIN, GPIO_IN);
    gpio_pull_up(POWER_KEY_PIN);
    s_state = WAIT_BOOT_RELEASE;
    s_raw_pressed = true;  /* Require a stable release even after USB boot. */
}

static uint16_t saturate_ms(uint32_t ms)
{
    return ms > UINT16_MAX ? UINT16_MAX : (uint16_t)ms;
}

void power_key_poll(uint32_t now)
{
    const bool pressed = !gpio_get(POWER_KEY_PIN);
    const uint32_t elapsed = now - s_changed_at;

    /* Settle the preceding sample first. A release at 7999 ms cancels
     * immediately, even if debounce finishes later. A first release sampled
     * at 8000 ms or later completes the hold on that same poll. */
    if (s_state == WAIT_BOOT_RELEASE) {
        if (!s_raw_pressed && elapsed >= DEBOUNCE_MS) {
            s_state = LATCHED;
        }
    } else {
        if (s_state == LATCHED && s_raw_pressed && elapsed >= POWER_KEY_OFF_HOLD_MS) {
            gpio_put(POWER_KEEP_PIN, 0);
            s_state = WAIT_OFF_RELEASE;
        }
        if (elapsed >= DEBOUNCE_MS && s_key.pressed != s_raw_pressed) {
            s_key.pressed = s_raw_pressed;
            if (s_raw_pressed) {
                s_pressed_at = s_changed_at;
            } else {
                s_key.last_hold_ms = saturate_ms(s_changed_at - s_pressed_at);
                ++s_key.release_sequence;
            }
        }
    }

    if (pressed != s_raw_pressed) {
        s_raw_pressed = pressed;
        s_changed_at = now;
    }
    /* USB may keep the board running. Never reassert GP2 or stop rendering. */
    if (s_state == WAIT_OFF_RELEASE && !pressed) {
        s_state = EXTERNAL_POWER;
    }
    s_key.shutdown_ms = 0;
    if (s_state == WAIT_OFF_RELEASE) {
        s_key.shutdown_ms = POWER_KEY_OFF_HOLD_MS;
    } else if (s_state == LATCHED && pressed && now - s_changed_at >= POWER_KEY_OFF_HINT_MS) {
        s_key.shutdown_ms = (uint16_t)(now - s_changed_at);
    }
    /* Do not count release debounce as extra time for the light beam. */
    s_key.hold_ms = s_key.pressed ? saturate_ms((pressed ? now : s_changed_at) - s_pressed_at) : 0;
}
