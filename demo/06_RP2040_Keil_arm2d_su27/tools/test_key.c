/* Host-only GPIO replay. Build in the project root with
 * gcc -std=c11 -Wall -Wextra -Werror -O3 -Itools/key_stubs tools/test_key.c -o build/test_key.exe */
#include <stdio.h>
#include <assert.h>
#include "../application/power_key.c"

static uint32_t epoch;

static void reset(bool down, uint32_t ms)
{
    epoch = ms;
    key_down = down;
    usb_boot_requests = 0;
    keep_high = keep_low = 0;
    power_key_init(epoch);
    assert(keep_high==1 && keep_low==0 && !power_key_shutdown_ms());
}

static void poll(unsigned ms, bool down)
{
    key_down = down;
    power_key_poll(epoch + ms);
}

static void edge(unsigned ms, bool down)
{
    poll(ms, down);
    poll(ms + 20, down);
}

static void expect(power_key_event_t event)
{
    assert(power_key_take_event() == event);
    assert(power_key_take_event() == POWER_KEY_NONE);
}

static unsigned second_press_tests(void)
{
    const unsigned first_ms[] = {20, 61, 123, 159};
    const unsigned gap_ms[] = {21, 55, 160, 300, 319};
    const unsigned second_ms[] = {21, 100, 159, 160, 251, 319, 320, 499, 999, 1000, 5000, 15000};
    unsigned count = 0;
    for (unsigned i=0; i<sizeof first_ms/sizeof *first_ms; ++i) {
        for (unsigned j=0; j<sizeof gap_ms/sizeof *gap_ms; ++j) {
            for (unsigned k=0; k<sizeof second_ms/sizeof *second_ms; ++k) {
                unsigned first = 30 + first_ms[i], second = first + gap_ms[j];
                unsigned hold = second_ms[k];
                reset(false, UINT32_MAX - 173);
                edge(30, true);
                edge(first, false);
                edge(second, true);
                for (unsigned elapsed=20; elapsed<hold; elapsed+=19) {
                    poll(second + elapsed, true);
                    assert(!power_key_firing());
                    expect(POWER_KEY_NONE);
                }
                edge(second + hold, false);
                poll(second + hold + 500, false);
                assert(!power_key_firing() && !usb_boot_requests);
                assert(keep_low == (hold >= POWER_OFF_MS));
                expect(hold >= POWER_OFF_MS ? POWER_KEY_NONE :
                       hold < 320 ? POWER_KEY_MISSILE :
                       hold < 1000 ? POWER_KEY_MIRROR : POWER_KEY_RECENTER);
                ++count;
            }
        }
    }
    return count;
}

static void shutdown_tests(void)
{
    reset(true,UINT32_MAX-3700);
    poll(15000,true);
    assert(!power_key_shutdown_ms() && !keep_low);
    edge(15020,false);
    poll(16200,false);
    edge(16300,true);
    poll(21299,true);
    assert(!power_key_shutdown_ms() && !keep_low);
    poll(21300,true);
    assert(power_key_shutdown_ms()==5000 && !keep_low);
    edge(24299,false);  /* 7999, confirmation after the deadline */
    assert(!keep_low && !power_key_shutdown_ms());

    for (unsigned lift=0;lift<2;lift++) {
        reset(false,UINT32_MAX-3000);
        edge(100,true);
        poll(8099,true);
        assert(power_key_shutdown_ms()==7999 && !keep_low);
        poll(8100+lift*5,!lift);
        assert(power_key_shutdown_ms()==8000 && keep_low==1);
        assert(power_key_firing());
        edge(8300,false);
        assert(!power_key_shutdown_ms() && !power_key_firing());
        /* USB can continue running, with the battery latch still low. */
        edge(9000,true);
        poll(19000,true);
        assert(power_key_firing() && !power_key_shutdown_ms());
        edge(19010,false);
        edge(20000,true);
        edge(20060,false);
        poll(20400,false);
        expect(POWER_KEY_BOOST);
        assert(keep_low==1 && keep_high==1 && !usb_boot_requests);
    }
    reset(false,0);
    edge(10,true);
    poll(8009,false);
    poll(8011,true); /* A break resets the shutdown timer even within UI debounce. */
    poll(8032,true);
    assert(!keep_low && !power_key_shutdown_ms());
    poll(16010,true);
    assert(!keep_low && power_key_shutdown_ms()==7999);
    poll(16011,true);
    assert(keep_low==1);
    puts("GP2 OK: cold start, 5 s warning, 7999 cancel, 8000 release, USB, wrap");
}

static void gun_tests(void)
{
    reset(false, UINT32_MAX - 50);
    edge(25, true);
    poll(184, true);
    assert(!power_key_firing());
    for (unsigned t=185; t<12000; t+=31) {
        poll(t, true);
        assert(power_key_firing());
        assert(!usb_boot_requests);
        expect(POWER_KEY_NONE);
    }
    edge(12000, false);
    assert(!power_key_firing());
    poll(12999, false);
    expect(POWER_KEY_NONE);

    /* Both samples that might straddle the threshold need a latched burst. */
    for (int active=0; active<2; active++) {
        reset(false, 0);
        edge(30, true);
        poll(189, true);
        if (active) poll(190, true);
        edge(190 + active, false);
        assert(power_key_firing());
        assert(!power_key_firing());
        poll(700, false);
        expect(POWER_KEY_NONE);
    }

    /* Noisy edges must not become separate taps. */
    reset(false, 0);
    poll(15, true);
    poll(22, false);
    edge(28, true);
    poll(110, false);
    edge(119, true);
    poll(188, true);
    assert(power_key_firing());
    edge(300, false);
    assert(!power_key_firing());
    poll(700, false);
    expect(POWER_KEY_NONE);
}

static void tap_tests(void)
{
    reset(false, 0);
    edge(24, true);
    edge(140, false);
    poll(459, false);
    expect(POWER_KEY_NONE);
    poll(460, false);
    expect(POWER_KEY_BOOST);
    assert(!power_key_firing());

    /* Exactly 320 ms belongs to a new press, even if polling skipped the gap. */
    reset(false, UINT32_MAX - 111);
    edge(0, true);
    edge(100, false);
    edge(420, true);
    expect(POWER_KEY_BOOST);
    poll(650, true);
    assert(power_key_firing());
    edge(6100, false);
    assert(!power_key_firing() && !usb_boot_requests);
    expect(POWER_KEY_NONE);

    /* Two full double-clicks without a frame callback in between. */
    reset(false, 0);
    for (unsigned i=0; i<4; i++) {
        edge(i*60, true);
        edge(i*60+30, false);
    }
    assert(power_key_take_event() == POWER_KEY_MISSILE);
    expect(POWER_KEY_MISSILE);
    assert(!power_key_firing());
}

static void boot_tests(void)
{
    reset(true, 0);
    poll(20000, true);
    assert(!power_key_firing() && !usb_boot_requests);
    edge(20001, false);
    edge(21001, true);             /* Confirmation window already closed. */
    poll(31001, true);
    assert(power_key_firing() && !usb_boot_requests);
    edge(31002, false);
    expect(POWER_KEY_NONE);

    reset(true, 0);
    edge(4999, false);
    edge(5200, true);
    poll(11200, true);
    assert(power_key_firing() && !usb_boot_requests);

    reset(true, UINT32_MAX - 3400);
    edge(5000, false);
    edge(5999, true);              /* Debounce crosses the gap deadline. */
    poll(10998, true);
    assert(!usb_boot_requests && !power_key_firing());
    poll(10999, true);
    poll(13500, true);
    assert(usb_boot_requests == 1);
    edge(13501, false);
    expect(POWER_KEY_NONE);
}

static void bootsel_tests(void)
{
    reset(false,0);
    edge(30,true);
    poll(200,true);
    assert(power_key_firing());
    power_key_bootsel_sample(UINT32_MAX-15,true);
    power_key_bootsel_sample(UINT32_MAX-7,false);    /* contact bounce */
    power_key_bootsel_sample(UINT32_MAX-2,true);
    power_key_bootsel_sample(16,true);
    expect(POWER_KEY_NONE);
    power_key_bootsel_sample(17,true);
    expect(POWER_KEY_BOOST);
    for (unsigned t=25;t<20000;t+=8) power_key_bootsel_sample(t,true);
    expect(POWER_KEY_NONE);
    assert(power_key_firing() && !usb_boot_requests);
    power_key_bootsel_sample(20005,false);
    power_key_bootsel_sample(20029,false);
    power_key_bootsel_sample(20037,true);
    power_key_bootsel_sample(20061,true);
    expect(POWER_KEY_BOOST);
    puts("BOOTSEL OK: debounce, wrap, one toggle per press while GP9 held");
}

int main(void)
{
    shutdown_tests();
    gun_tests();
    tap_tests();
    boot_tests();
    bootsel_tests();
    printf("GP9 OK: hold, debounce, latch, boot isolation, wrap, %u second-press cases\n",
           second_press_tests());
    return 0;
}
