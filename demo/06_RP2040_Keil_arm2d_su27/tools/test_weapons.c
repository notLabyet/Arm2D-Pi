/* Native tests for the same fixed-step weapons as the RP2040 build. */
#include <assert.h>
#include <stdio.h>
#include "../3d/flight_sim.h"

static void step(int ticks,bool trigger,bool request)
{
    for (int i=0;i<ticks;i++) {
        flight_advance(sim.last_ms+STEP_MS,
            (flight_input_t){.valid=true,.gun=trigger,.missile=request && !i});
        assert(sim.lock>=0 && sim.lock<=LOCK_TICKS);
        assert(sim.cooldown>=0 && sim.cooldown<=RELOAD);
        assert(sim.shot<0 || (sim.remaining>0 && !sim.enemy[sim.shot].wait));
    }
}

static void burst(void)
{
    flight_reset();
    flight_advance(1,(flight_input_t){.valid=true,.gun=true});
    step(1,false,false);
    assert(sim.feed==1 && !sim.pending_gun);
    step(10,false,false);
    assert(sim.feed==1 && sim.enemy[0].hp==FOE_HP-1);
    flight_reset();
    step(12,true,false);                  /* ticks 1, 4, 7 and 10 */
    step(9,false,false);
    assert(!sim.trigger && sim.feed==4 && !sim.muzzle);
    assert(sim.enemy[0].hp==FOE_HP-4 && sim.confirm && !sim.kills);
    step(6,false,false);
    assert(!sim.kills && sim.feed==4 && !sim.confirm);
    step(1,true,false);
    step(11,false,false);
    assert(sim.feed==5 && sim.kills==1 && sim.smoke && sim.enemy[0].wait);
    step(100,false,false);
    assert(!sim.enemy[0].wait && sim.enemy[0].hp==FOE_HP && sim.kills==1);
    puts("gun OK: 4 hits, release, 5th hit, kill and replacement");

    flight_reset();
    step(50,true,false);
    assert(sim.kills==1 && sim.feed==17%ROUNDS);
    step(20,false,false);
    for (int i=0;i<ROUNDS;i++) assert(!sim.rounds[i].life);
    puts("gun OK: held for 1 s, 17 shots, all rounds expire");
}

static void guided(void)
{
    flight_reset();
    step(LOCK_TICKS-1,false,false);
    assert(sim.lock==LOCK_TICKS-1 && !sim.remaining);
    step(9,false,false);
    assert(sim.lock==LOCK_TICKS && sim.tracking==0 && !sim.remaining);
    /* A double press received between ticks survives until the next step. */
    flight_advance(sim.last_ms+1,(flight_input_t){.valid=true,.missile=true});
    assert(sim.pending_missile && !sim.remaining);
    step(1,false,false);
    assert(sim.shot==0 && sim.remaining>0 && !sim.pending_missile);
    int ttl=sim.remaining;
    step(1,false,true);
    assert(sim.denied && sim.cooldown==RELOAD-1 && sim.remaining==ttl-1);
    step(ttl-1,false,false);
    assert(sim.kills==1 && !sim.remaining && sim.shot<0 && sim.smoke);
    step(RELOAD-ttl-1,false,false);
    assert(sim.cooldown==1 && !sim.remaining);
    step(1,false,true);
    assert(sim.cooldown==RELOAD && sim.remaining);
    puts("missile OK: manual lock, latched event, one shot, reload");

    flight_reset();
    step(LOCK_TICKS,false,false);
    step(25,true,true);
    assert(sim.kills==1 && !sim.remaining && sim.shot<0);
    step(34,false,false);
    assert(sim.kills==1);
    puts("simultaneous weapons OK: a gun kill cancels the same target's intercept");
}

static void ballistic(void)
{
    flight_reset();
    step(1,false,true);
    assert(sim.shot<0 && sim.remaining && !sim.lock);
    step(13,false,false);
    assert(sim.kills==1 && !sim.remaining && sim.smoke);

    flight_reset();
    for (int i=0;i<FOES;i++) sim.enemy[i].wait=90;
    step(1,false,true);
    assert(sim.shot<0 && sim.remaining);
    step(34,false,false);
    assert(!sim.kills && !sim.remaining && sim.cooldown);
    puts("missile OK: unguided direct hit and miss");
}

int main(void)
{
    burst();
    guided();
    ballistic();
    return 0;
}
