/* SPDX-License-Identifier: Apache-2.0
 * From the demo root:
 * gcc -std=c11 -Wall -Wextra -Werror -Itests -Iapplication
 *     tests/test_power_key.c application/power_key_service.c -o test_key
 * Run once per scenario: test_key, test_key release, test_key wrap.
 */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "power_key_service.h"
#include "hardware/gpio.h"
#define BLACKHOLE_HOST_TEST 1
#define FLIP_MULTICORE_ENABLE 0
#include "../blackhole/arm_2d_scene_blackhole.c"

static bool key_down, latch_high, output, pullup;
static unsigned rises, drops;

void gpio_init(unsigned pin) { assert(pin == 2 || pin == 9); }
void gpio_set_function(unsigned pin, unsigned function)
{
    assert((pin == 2 || pin == 9) && function == GPIO_FUNC_SIO);
}
void gpio_set_dir(unsigned pin, bool out)
{
    assert((pin == 2 && out) || (pin == 9 && !out));
    if (pin == 2) {
        assert(latch_high); /* No low glitch when enabling GP2. */
        output = true;
    }
}
void gpio_pull_up(unsigned pin) { assert(pin == 9); pullup = true; }
void gpio_put(unsigned pin, bool high)
{
    assert(pin == 2);
    latch_high = high;
    if (high) ++rises;
    else ++drops;
}
bool gpio_get(unsigned pin)
{
    assert(pin == 9 && pullup);
    return !key_down;
}

static power_key_snapshot_t sample(uint32_t now, bool down)
{
    key_down = down;
    power_key_poll(now);
    power_key_snapshot_t key = power_key_get_snapshot();
    s_tBlackhole.shutdown_ms = key.shutdown_ms;
    return key;
}

/* Exercise the same RGB565 renderer used by the display adapter. Every
 * partial tile must match the full frame, including unaligned padded rows. */
static void check_prompt(unsigned ms, bool show)
{
    enum { W = 320, H = 240, STRIDE = 2 * W + 3 };
    static uint16_t frame[H][W];
    static uint8_t tiles[STRIDE * H + 1];
    assert(s_tBlackhole.shutdown_ms == ms);
    assert(blackhole_render_roi(0, 0, W, H, (uint8_t *)frame, 2 * W));
    memset(tiles, 0xa5, sizeof(tiles));
    for (int y = 0; y < H; y += 11) {
        for (int x = 0; x < W; x += 37) {
            int w = x + 37 <= W ? 37 : W - x;
            int h = y + 11 <= H ? 11 : H - y;
            assert(blackhole_render_roi(x, y, w, h, tiles + 1 + y * STRIDE + x * 2, STRIDE));
        }
    }
    assert(tiles[0] == 0xa5);
    for (int y = 0; y < H; ++y) {
        assert(!memcmp(tiles + 1 + y * STRIDE, frame[y], W * 2));
        for (int x = W * 2; x < STRIDE; ++x) assert(tiles[1 + y * STRIDE + x] == 0xa5);
        for (int x = 0; x < 40; ++x) assert(!frame[y][x] && !frame[y][W - 1 - x]);
    }
    if (!ms) {
        assert(frame[23][120] != 0x1082);
        return;
    }
    assert(frame[23][120] == 0x1082);
    if (ms < 8000) {
        static const unsigned char digits[][7] = {
            {30, 1, 1, 14, 1, 1, 30}, {14, 17, 1, 2, 4, 8, 31}, {4, 12, 4, 4, 4, 4, 14}
        };
        for (int y = 0; y < 7; ++y) {
            for (int x = 0; x < 5; ++x) {
                bool expected = (digits[(ms - 5000) / 1000][y] & (16 >> x)) != 0;
                assert((frame[30 + y * 2][203 + x * 2] == 0xfe05) == expected);
            }
        }
        unsigned fill = ((8000 - ms) * 106 + 2999) / 3000;
        for (unsigned x = 0; x < 106; ++x)
            assert(frame[49][107 + x] == (x < fill ? 0xfe05 : 0x49c3));
    } else {
        assert(frame[34][119] == 0xfe05 && frame[34][107] == 0x1082);
    }
    if (show) {
        printf("%u ms\n", ms);
        for (int y = 0; y < 7; ++y) {
            for (int x = 107; x < 213; x += 2)
                putchar(frame[(ms == 8000 ? 34 : 30) + y * 2][x] == 0xfe05 ? '#' : ' ');
            putchar('\n');
        }
    }
}

int main(int argc, char **argv)
{
    const bool release = argc == 2 && strcmp(argv[1], "release") == 0;
    const bool wrap = argc == 2 && strcmp(argv[1], "wrap") == 0;
    assert(argc == 1 || release || wrap);
    assert(POWER_KEY_OFF_HOLD_MS == 8000u);
    blackhole_init(0);
    power_key_init();
    assert(latch_high && output && pullup && rises == 1 && !drops);

    /* A startup press and a bouncing release are ignored even after 8 s. */
    if (!wrap) {
        sample(1000, true);
        assert(!sample(12000, true).pressed);
        sample(12005, false);
        sample(12024, true);
        assert(!sample(24000, true).pressed);
    }
    sample(25000, false);
    sample(25020, false);
    assert(latch_high && !drops && !power_key_get_snapshot().shutdown_ms);
    assert(power_key_get_snapshot().release_sequence == 0);

    /* A short bounce produces no beam or release. */
    sample(26000, true);
    sample(26008, false);
    assert(!sample(26035, false).release_sequence);
    sample(27000, true);
    assert(!sample(27019, true).pressed);
    assert(sample(27020, true).pressed);
    assert(sample(27180, true).hold_ms == 180);
    sample(27200, false);
    assert(sample(27220, false).last_hold_ms == 200);

    /* An observed release at 7999 ms wins over the UI debounce interval. */
    sample(40000, true);
    sample(40020, true);
    sample(47995, true);
    sample(47999, false);
    check_prompt(0, false);
    assert(sample(48005, false).hold_ms == 7999);
    power_key_snapshot_t key = sample(48019, false);
    assert(!key.pressed && key.last_hold_ms == 7999 && key.release_sequence == 2);
    assert(latch_high && !drops && !key.shutdown_ms);

    /* Even a brief observed interruption restarts the continuous-hold clock. */
    sample(50000, true);
    sample(50020, true);
    sample(57999, false);
    sample(58002, true);
    sample(58030, true);
    sample(58100, false);
    sample(58120, false);
    assert(!drops && latch_high);

    /* The final hold spans UINT32_MAX in the wrap scenario. */
    const uint32_t start = wrap ? UINT32_MAX - 1234u : 900000u;
    sample(start, true);
    sample(start + 25, true);
    sample(start + 4999, true);
    check_prompt(0, false);
    const uint16_t steps[] = {5000, 5999, 6000, 6999, 7000, 7995};
    for (unsigned i = 0; i < sizeof(steps)/sizeof(steps[0]); ++i) {
        unsigned ms = steps[i];
        sample(start + ms, true);
        check_prompt(ms, argc == 1 && ms % 1000 == 0);
    }
    assert(!drops && latch_high);
    if (release) {
        sample(start + 8005, false); /* First observed release after threshold. */
    } else {
        sample(start + 7999, true);
        assert(!drops && latch_high);
        sample(start + 8000, true);
    }

    assert(!latch_high && drops == 1);
    if (!release) {
        check_prompt(8000, argc == 1);
        sample(start + 8300, true);
        assert(power_key_get_snapshot().shutdown_ms == 8000);
    }
    sample(start + 8400, false);
    check_prompt(0, false);
    assert(!sample(start + 8420, false).pressed);

    /* With USB connected, the next hold can still emit light. The board must
     * neither drive GP2 high again nor repeat the shutdown countdown. */
    power_key_init();
    sample(start + 9000, true);
    sample(start + 9020, true);
    key = sample(start + 9180, true);
    assert(key.pressed && key.hold_ms == 180 && !key.shutdown_ms);
    blackhole_update(start + 9180, 0, 0, key.pressed, key.hold_ms, 0);
    assert(s_tBlackhole.ray_emitting);
    key = sample(start + 18000, true);
    assert(key.pressed && key.hold_ms == 9000 && !key.shutdown_ms);
    key = sample(start + 99000, true);
    assert(key.hold_ms == UINT16_MAX && !key.shutdown_ms);
    sample(start + 99100, false);
    key = sample(start + 99120, false);
    assert(!key.pressed && key.last_hold_ms == UINT16_MAX);
    assert(!latch_high && rises == 1 && drops == 1);
    puts(release ? "PASS release" : wrap ? "PASS wrap" : "PASS hold and USB");
    return 0;
}
