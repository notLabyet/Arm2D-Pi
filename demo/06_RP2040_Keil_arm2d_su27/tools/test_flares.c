/* Native replay against the same two source files as the firmware.
 * gcc -std=c11 -Wall -Wextra -Werror -O3 -ftrapv tools/test_flares.c 3d/flight_sim.c 3d/opposition.c -o build/test_flares.exe */
#include <assert.h>
#include <stdio.h>
#include "../3d/opposition.h"

static void step(int n)
{
    while (n-- > 0) {
        flight_advance(sim.last_ms+STEP_MS,(flight_input_t){.valid=true});
        assert(!sim.down);
        for (int i=0;i<FOES;i++) {
            foe_t *a=sim.enemy+i;
            assert(a->flares>=0 && a->flares<=(is_f15(i)?2:1));
            assert(a->flare_cd>=0 && a->flare_cd<=FLARE_COOLDOWN);
            assert(a->flare_time>=0 && a->flare_time<=FLARE_TICKS);
        }
    }
}

/* Stage the chosen contact at the reticle with a completed lock. All
 * ordnance, cooldowns and evasive manoeuvres use the normal tick path. */
static void launch(int i,int distance,bool gun)
{
    assert(!sim.cooldown && !sim.remaining && !sim.enemy[i].wait);
    sim.enemy[i].p=(vec_t){0,0,distance*M};
    sim.tracking=i;
    sim.lock=LOCK_TICKS;
    flight_advance(sim.last_ms+STEP_MS,
                   (flight_input_t){.valid=true,.missile=true,.gun=gun});
    assert(sim.shot==i && sim.remaining>0 && !sim.diverted);
}

static void expect_hit(int i)
{
    int ammo=sim.enemy[i].flares;
    int kills=sim.kills;
    step(sim.remaining);
    assert(sim.enemy[i].wait && sim.kills==kills+1);
    assert(!sim.diverted && !sim.decoy.life && sim.enemy[i].flares==ammo);
    step(sim.cooldown);
}

static void expect_diversion(int i)
{
    foe_t *a=sim.enemy+i;
    int ammo=a->flares;
    int kills=sim.kills;
    int reaction=is_f15(i)?10:12;
    step(reaction);
    assert(sim.shot==i && !sim.diverted && a->flares==ammo);
    step(1);
    assert(sim.shot<0 && sim.diverted && sim.decoy.owner==i);
    assert(a->flares==ammo-1 && a->flare_cd==FLARE_COOLDOWN);
    assert(sim.decoy.life==45 && a->flare_time==45);
    step(sim.remaining);
    vec_t target=flare_position(0,FLARE_TICKS-sim.decoy.life);
    assert(sim.rocket.x==target.x && sim.rocket.y==target.y && sim.rocket.z==target.z);
    assert(!sim.diverted && sim.kills==kills && !a->wait);
    step(sim.decoy.life);
    assert(!a->flare_time && a->flares==ammo-1);
    step(sim.cooldown);
}

static void opening_pass(void)
{
    /* Reproduce a diversion without repositioning or seeding the lock. */
    flight_reset();
    step(100);
    assert(sim.tracking==0 && sim.lock==LOCK_TICKS);
    flight_advance(sim.last_ms+STEP_MS,(flight_input_t){.valid=true,.missile=true});
    assert(sim.shot==0);
    expect_diversion(0);
    puts("Straight flight, natural lock and a launch at 2.02 s divert to a flare");
}

static void vulnerable(void)
{
    flight_reset();
    assert(sim.enemy[0].flares==1 && sim.enemy[1].flares==2 && sim.enemy[2].flares==1);
    step(98);
    launch(0,250,false);                 /* Launched before two seconds. */
    expect_hit(0);
    launch(1,75,false);
    expect_hit(1);
    flight_reset();
    step(110);
    launch(1,155,true);
    step(10);
    assert(sim.enemy[1].flash && sim.enemy[1].hp<FOE_HP);
    expect_hit(1);
    puts("Opening, close shots and gun suppression bypass flares");
}

static void consecutive(void)
{
    flight_reset();
    step(110);
    launch(1,250,false);
    expect_diversion(1);
    launch(2,250,false);
    expect_hit(2);                        /* Protected across opponents. */
    assert(sim.enemy[1].flare_cd>0 && sim.enemy[1].flares==1);
    launch(1,250,false);
    expect_hit(1);                        /* F-15 still cooling down. */
    step(sim.enemy[1].wait);
    assert(sim.enemy[1].flares==2 && !sim.enemy[1].flare_cd);
    puts("Global follow-up protection, cooldown and replacement passed");
}

static void inventory(void)
{
    flight_reset();
    step(110);
    launch(1,250,false);
    expect_diversion(1);
    launch(0,250,false);
    expect_hit(0);
    step(sim.enemy[1].flare_cd);
    launch(1,250,false);
    expect_diversion(1);
    assert(!sim.enemy[1].flares);
    launch(0,250,false);
    expect_hit(0);
    step(sim.enemy[1].flare_cd);
    assert(!sim.enemy[1].flares);
    launch(1,250,false);
    expect_hit(1);

    flight_reset();
    step(110);
    launch(2,250,false);
    expect_diversion(2);
    foe_t *a=sim.enemy+2;
    assert(!a->flares);
    a->p.x=680*M;                        /* Fly out of the engagement. */
    step(1);
    assert(a->wait && a->hp);
    step(a->wait);
    assert(!a->wait && !a->flares && a->flare_cd);
    step(a->flare_cd);
    assert(!a->flares);
    puts("F-15 two salvos, F-16 one, no timed or off-screen restock");
}

int main(void)
{
    opening_pass();
    vulnerable();
    consecutive();
    inventory();
    return 0;
}
