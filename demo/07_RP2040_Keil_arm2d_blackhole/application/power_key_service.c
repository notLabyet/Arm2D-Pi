/* Board power state machine moved from main.c; startup behaviour preserved.
 * Debounced UI input remains active when the optional power-off hold is disabled.
 * SPDX-License-Identifier: Apache-2.0
 */
#include "power_key_service.h"
#include "hardware/gpio.h"

#define POWER_KEEP_PIN 2
#define POWER_UP_CHECK_PIN 9
#define POWER_KEY_DEBOUNCE_MS 20u
enum power_state_t {POWER_START,POWER_SOURCE_CHECK,POWER_WAIT_UP,
                    POWER_WAIT_RELEASE,POWER_ACTIVE,POWER_OFF};
static enum power_state_t s_tState;
static uint32_t s_wDelay,s_wRawChanged,s_wPressedAt;
static bool s_bRawPressed;
static power_key_snapshot_t s_tKey;

power_key_snapshot_t power_key_get_snapshot(void) {return s_tKey;}
bool power_key_is_powering_off(void) {return s_tState==POWER_OFF;}

static void power_key_update_cache(uint32_t now,bool pressed)
{
    if(pressed!=s_bRawPressed) {s_bRawPressed=pressed;s_wRawChanged=now;}
    if(now-s_wRawChanged>=POWER_KEY_DEBOUNCE_MS && pressed!=s_tKey.pressed) {
        s_tKey.pressed=pressed;
        if(pressed) s_wPressedAt=s_wRawChanged;
        else {
            uint32_t duration=s_wRawChanged-s_wPressedAt;
            s_tKey.last_hold_ms=(uint16_t)(duration>65535u?65535u:duration);
            s_tKey.release_sequence++;
        }
    }
    uint32_t held=s_tKey.pressed?now-s_wPressedAt:0;
    s_tKey.hold_ms=(uint16_t)(held>65535u?65535u:held);
}

void power_key_poll(uint32_t now)
{
    if(s_tState==POWER_START) {
        gpio_init(POWER_KEEP_PIN);
        gpio_set_function(POWER_KEEP_PIN,GPIO_FUNC_SIO);
        gpio_set_dir(POWER_KEEP_PIN,GPIO_OUT);
        gpio_put(POWER_KEEP_PIN,1);
        gpio_init(POWER_UP_CHECK_PIN);
        gpio_set_function(POWER_UP_CHECK_PIN,GPIO_FUNC_SIO);
        gpio_set_dir(POWER_UP_CHECK_PIN,GPIO_IN);
        gpio_pull_up(POWER_UP_CHECK_PIN);
        s_wDelay=now;s_tState=POWER_SOURCE_CHECK;return;
    }
    bool pressed=gpio_get(POWER_UP_CHECK_PIN)==0;
    switch(s_tState) {
    case POWER_SOURCE_CHECK:
        s_wDelay=now;
        if(pressed)s_tState=POWER_WAIT_RELEASE;
        else {gpio_put(POWER_KEEP_PIN,0);s_tState=POWER_WAIT_UP;}
        break;
    case POWER_WAIT_UP:
        if(!pressed)s_wDelay=now;
        else if(now-s_wDelay>=POWER_KEY_DEBOUNCE_MS) {
            gpio_put(POWER_KEEP_PIN,1);s_wDelay=now;s_tState=POWER_WAIT_RELEASE;
        }
        break;
    case POWER_WAIT_RELEASE:
        if(pressed)s_wDelay=now;
        else if(now-s_wDelay>=POWER_KEY_DEBOUNCE_MS) {
            s_wDelay=now;s_wRawChanged=now;s_bRawPressed=false;s_tState=POWER_ACTIVE;
        }
        break;
    case POWER_ACTIVE:
        power_key_update_cache(now,pressed);
#if POWER_KEY_OFF_ENABLE
        if(!pressed)s_wDelay=now;
        else if(now-s_wDelay>=POWER_KEY_OFF_HOLD_MS) {
            s_tKey.pressed=false;s_tKey.hold_ms=0;s_tState=POWER_OFF;
        }
#endif
        break;
    case POWER_OFF:
        gpio_put(POWER_KEEP_PIN,0);break;
    default:
        s_tState=POWER_START;break;
    }
}
