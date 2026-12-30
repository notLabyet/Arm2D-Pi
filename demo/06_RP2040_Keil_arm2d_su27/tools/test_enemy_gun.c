/* Host replay. Build in the project root with
 * gcc -std=c11 -Wall -Wextra -Werror -O3 -ftrapv tools/test_enemy_gun.c 3d/flight_sim.c 3d/opposition.c -o build/test_enemy_gun.exe */
#include <assert.h>
#include <stdio.h>
#include "../3d/opposition.h"

static void fly(int bank,int pitch)
{
    flight_advance(sim.last_ms+STEP_MS,
                   (flight_input_t){.valid=true,.bank=bank,.pitch=pitch});
    assert(!sim.down && !sim.kills);
    if (sim.gunner>=0)
        assert(!sim.inbound && sim.threat<0 && !sim.gun_hit);
}

static void quiet(int ticks)
{
    for (int i=0;i<ticks;i++) {
        fly(0,0);
        assert(sim.threat<0 && !sim.inbound && sim.gunner<0 && !sim.gun_hit);
    }
}

/* One pilot with one salvo makes it easy to check cancellation, ammo
 * accounting and the precise frame of damage independently of missiles. */
static void gun_only(void)
{
    flight_reset();
    for (int i=0;i<FOES;i++) {
        sim.enemy[i].missiles=0;
        sim.enemy[i].rounds=i==1?GUN_SALVO:0;
    }
    for (int n=0;n<700 && !sim.gun_aim;n++) fly(0,0);
    assert(sim.gunner==1 && sim.gun_aim==1 && !sim.gun_burst);
}

static void burst(bool evade)
{
    gun_only();
    for (int i=1;i<GUN_AIM_TICKS;i++) {
        assert(sim.gun_aim==i && sim.enemy[1].rounds==GUN_SALVO);
        fly(0,0);
    }
    for (int left=GUN_BURST_TICKS;left>0;left--) {
        assert(sim.gun_burst==left && sim.gunner==1);
        assert(!sim.enemy[1].rounds && sim.hull==HULL && !sim.gun_hit);
        fly(evade?256:0,0);
    }
    assert(sim.gunner<0 && !sim.gun_aim && !sim.gun_burst);
    assert(sim.gun_hit==!evade && sim.hull==HULL-!evade);
    assert((sim.evaded>0)==evade);
    quiet(1500);
    assert(sim.hull==HULL-!evade && !sim.enemy[1].rounds);
}

static void preempt(void)
{
    gun_only();
    for (int n=0;n<20 && sim.gunner>=0;n++) fly(0,256);
    assert(sim.gunner<0 && sim.evaded && sim.hull==HULL);
    assert(sim.enemy[1].rounds==GUN_SALVO);
    quiet(GUN_COOLDOWN);
    for (int n=0;n<900 && !sim.gun_burst;n++) fly(0,0);
    assert(sim.gun_burst && !sim.enemy[1].rounds);
    puts("Aim break, retry, single damage tick and mid-burst dodge passed");
}

static void inventory(void)
{
    flight_reset();
    int missiles=0,bursts=0;
    for (int i=0;i<FOES;i++) {
        assert(sim.enemy[i].missiles==(is_f15(i)?2:1));
        assert(sim.enemy[i].rounds==(is_f15(i)?18:12));
    }
    /* Evade only after the attacker has committed the ammunition. Every
     * pilot must eventually exhaust both stores without a reload. */
    for (int n=0;n<12000;n++) {
        int old_missiles=0,old_rounds=0;
        for (int i=0;i<FOES;i++) {
            old_missiles+=sim.enemy[i].missiles;
            old_rounds+=sim.enemy[i].rounds;
        }
        if (!old_missiles && !old_rounds && !sim.inbound && !sim.gun_burst) break;
        fly((sim.inbound || sim.gun_burst)?256:0,0);
        assert(sim.hull==HULL);
        if (sim.inbound==INBOUND_TICKS) {
            ++missiles;
            --old_missiles;
        }
        if (sim.gun_burst==GUN_BURST_TICKS) {
            ++bursts;
            old_rounds-=GUN_SALVO;
        }
        for (int i=0;i<FOES;i++) {
            assert(sim.enemy[i].missiles>=0 && sim.enemy[i].rounds>=0);
            old_missiles-=sim.enemy[i].missiles;
            old_rounds-=sim.enemy[i].rounds;
        }
        assert(!old_missiles && !old_rounds);
    }
    assert(missiles==4 && bursts==7);
    printf("All %d missiles and %d six-round bursts spent by %u ms\n",
           missiles,bursts,(unsigned)sim.last_ms);
    quiet(3000);
    for (int i=0;i<FOES;i++)
        assert(!sim.enemy[i].missiles && !sim.enemy[i].rounds);
}

static void recycle(void)
{
    flight_reset();
    foe_t *a=sim.enemy+1;
    a->hp=2;
    a->missiles=1;
    a->rounds=GUN_SALVO;
    a->p.x=680*M;
    fly(0,0);
    assert(a->wait);
    for (int n=a->wait;n>0;n--) fly(0,0);
    assert(!a->wait && a->hp==2 && a->missiles==1 && a->rounds==GUN_SALVO);
    a->hp=0;
    a->wait=1;
    fly(0,0);
    assert(!a->wait && a->hp==FOE_HP && a->missiles==2 && a->rounds==18);
    puts("Leaving the arena preserves HP and ammo, a new jet starts full");
}

int main(void)
{
    burst(false);
    burst(true);
    preempt();
    inventory();
    recycle();
    return 0;
}
