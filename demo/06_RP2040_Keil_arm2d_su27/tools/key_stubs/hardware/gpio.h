/* Host harness only. Pull-up, active-low GP9. */
#pragma once
#include <assert.h>
#include <stdbool.h>
enum { GPIO_FUNC_SIO, GPIO_OUT, GPIO_IN };
static bool key_down;
static unsigned keep_high,keep_low;
static void gpio_init(int pin) { assert(pin==2 || pin==9); }
static void gpio_set_function(int pin,int fn) { assert((pin==2 || pin==9) && fn==GPIO_FUNC_SIO); }
static void gpio_put(int pin,int level) {
    assert(pin==2 && (level==1 || level==0));
    if (level) ++keep_high; else ++keep_low;
}
static void gpio_set_dir(int pin,int dir) { assert((pin==2 && dir==GPIO_OUT) || (pin==9 && dir==GPIO_IN)); }
static void gpio_pull_up(int pin) { assert(pin==9); }
static bool gpio_get(int pin) { assert(pin==9); return !key_down; }
