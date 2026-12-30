/* SPDX-License-Identifier: Apache-2.0
 * Core 0 polls GP9 between PFBs. Gameplay and boot gestures are disjoint. */
#include "power_key.h"
#include "hardware/gpio.h"
#include "pico/bootrom.h"

#define POWER_KEEP_PIN 2
#define POWER_KEY_PIN 9

enum {
    DEBOUNCE_MS = 20, GUN_MS = 160, DOUBLE_MS = 320, RECENTER_MS = 1000,
    BOOT_HOLD_MS = 5000, BOOT_GAP_MS = 1000
};

static enum {
    IDLE, FIRST_DOWN, TAP_GAP, SECOND_DOWN,
    STARTUP_DOWN, BOOT_GAP, BOOT_CONFIRM, BOOT_SENT
} s_tState;
static bool s_bRawPressed, s_bPressed, s_bFirePending;
static volatile bool s_bFiring;
static uint32_t s_wReleaseMs, s_wChangedMs, s_wPressedMs;
static power_key_event_t s_tPending, s_tNext;
static bool s_bootRaw,s_bootDown;
static uint32_t s_bootChanged;
static bool s_bKeepReleased;
static uint16_t s_hwShutdown;

void power_key_init(uint32_t now_ms)
{
    gpio_init(POWER_KEEP_PIN);
    gpio_set_function(POWER_KEEP_PIN, GPIO_FUNC_SIO);
    gpio_put(POWER_KEEP_PIN, 1);
    gpio_set_dir(POWER_KEEP_PIN, GPIO_OUT);
    gpio_init(POWER_KEY_PIN);
    gpio_set_function(POWER_KEY_PIN, GPIO_FUNC_SIO);
    gpio_set_dir(POWER_KEY_PIN, GPIO_IN);
    gpio_pull_up(POWER_KEY_PIN);
    s_bRawPressed = s_bPressed = !gpio_get(POWER_KEY_PIN);
    s_tState = s_bPressed ? STARTUP_DOWN : IDLE;
    s_bootRaw=s_bootDown=false;
    s_bootChanged=now_ms;
    s_bKeepReleased=false;
    s_hwShutdown=0;
    s_bFiring = s_bFirePending = false;
    s_tPending = s_tNext = POWER_KEY_NONE;
    s_wChangedMs = s_wPressedMs = s_wReleaseMs = now_ms;
}

static void post_event(power_key_event_t event)
{
    if (s_tPending == POWER_KEY_NONE) s_tPending = event;
    else s_tNext = event;
}

/* Independent debouncer. A long press is still just one toggle. */
void power_key_bootsel_sample(uint32_t now_ms,bool pressed)
{
    if (s_bootRaw!=pressed) {
        s_bootRaw=pressed;
        s_bootChanged=now_ms;
    } else if (s_bootDown!=pressed && now_ms-s_bootChanged>=DEBOUNCE_MS) {
        s_bootDown=pressed;
        if (pressed) post_event(POWER_KEY_BOOST);
    }
}

static void released(uint32_t duration)
{
    s_wReleaseMs = s_wChangedMs;
    if (s_tState == STARTUP_DOWN && duration >= BOOT_HOLD_MS) {
        /* Only a key already held during power-up can arm the ROM gesture. */
        s_tState = BOOT_GAP;
        return;
    }
    if (s_tState == FIRST_DOWN) {
        if (duration < GUN_MS) {
            s_tState = TAP_GAP;
            return;
        }
        /* A threshold crossing can fall entirely between two polls. */
        if (!s_bFiring) s_bFirePending = true;
        s_bFiring = false;
    } else if (s_tState == SECOND_DOWN && s_hwShutdown != POWER_OFF_MS) {
        /* The second press never starts the gun or enters ROM. */
        post_event(duration < DOUBLE_MS ? POWER_KEY_MISSILE :
                   duration < RECENTER_MS ? POWER_KEY_MIRROR : POWER_KEY_RECENTER);
    }
    s_tState = IDLE;
    s_hwShutdown = 0;
}

uint16_t power_key_shutdown_ms(void)
{
    return s_hwShutdown;
}

void power_key_poll(uint32_t now_ms)
{
    bool pressed = !gpio_get(POWER_KEY_PIN);
    /* Measure one uninterrupted physical press, including its initial debounce.
     * Check the preceding level first: a release sampled at 7999 ms cancels
     * even if debounce completes later. Ignore startup and ROM gestures. */
    if (!s_bKeepReleased && (s_tState==FIRST_DOWN || s_tState==SECOND_DOWN)) {
        uint32_t down_ms = s_bRawPressed ? now_ms - s_wChangedMs : 0;
        if (down_ms >= POWER_OFF_MS) {
            gpio_put(POWER_KEEP_PIN, 0);
            s_bKeepReleased = true;
            s_hwShutdown = POWER_OFF_MS;
            /* POWER itself still supplies the board until release. USB may
             * continue powering it indefinitely, so never halt the render loop. */
        } else {
            s_hwShutdown = pressed && down_ms >= POWER_WARN_MS ? (uint16_t)down_ms : 0;
        }
    }
    if (pressed != s_bRawPressed) {
        s_bRawPressed = pressed;
        s_wChangedMs = now_ms;
    }
    /* Use the start of a candidate press for the gap, so a second press at
     * 319 ms still counts even when its debounce ends after the deadline. */
    uint32_t gap = (pressed ? s_wChangedMs : now_ms) - s_wReleaseMs;
    if (s_tState == TAP_GAP && gap >= DOUBLE_MS) {
        post_event(POWER_KEY_BOOST);
        s_tState = IDLE;
    } else if (s_tState == BOOT_GAP && gap >= BOOT_GAP_MS) {
        s_tState = IDLE;
    }
    if (now_ms - s_wChangedMs < DEBOUNCE_MS) return;
    if (pressed != s_bPressed) {
        s_bPressed = pressed;
        if (!pressed) {
            released(s_wChangedMs - s_wPressedMs);
            return;
        }
        s_wPressedMs = s_wChangedMs;
        s_tState = s_tState == TAP_GAP ? SECOND_DOWN :
                   s_tState == BOOT_GAP ? BOOT_CONFIRM : FIRST_DOWN;
    }
    uint32_t held = now_ms - s_wPressedMs;
    if (s_tState == FIRST_DOWN && !s_bFiring && held >= GUN_MS) {
        s_bFiring = true;
        s_bFirePending = true;
    }
    if (s_tState == BOOT_CONFIRM && held >= BOOT_HOLD_MS) {
        s_tState = BOOT_SENT;
        reset_usb_boot(0, 0);
    }
}

bool power_key_firing(void)
{
    bool fire = s_bFiring || s_bFirePending;
    s_bFirePending = false;
    return fire;
}

power_key_event_t power_key_take_event(void)
{
    power_key_event_t event = s_tPending;
    s_tPending = s_tNext;
    s_tNext = POWER_KEY_NONE;
    return event;
}
