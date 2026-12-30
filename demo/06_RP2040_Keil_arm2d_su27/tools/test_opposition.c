/* Host-side simulation. Build from the project root with
 * gcc -std=c11 -Wall -Wextra -Werror -O3 -ftrapv tools/test_opposition.c 3d/flight_sim.c 3d/opposition.c -o build/test_opposition.exe */
#include <assert.h>
#include <stdio.h>
#include "../3d/opposition.h"

static const flight_input_t level={.valid=true};

static void advance(flight_input_t in)
{
    flight_advance(sim.last_ms+STEP_MS,in);
    assert(sim.hull>=0 && sim.hull<=HULL);
    assert((sim.hull==0)==(sim.down>0));
    assert(sim.danger>=0 && sim.danger<TAIL_LOCK_TICKS);
    assert(sim.inbound>=0 && sim.inbound<=INBOUND_TICKS);
    assert((sim.threat>=0)==(sim.danger>0));
    assert((sim.gunner>=0)==(sim.gun_aim>0));
    assert(sim.gun_aim>=0 && sim.gun_aim<=GUN_AIM_TICKS);
    assert(sim.gun_burst>=0 && sim.gun_burst<=GUN_BURST_TICKS);
    if (sim.gun_burst) assert(sim.gun_aim==GUN_AIM_TICKS);
    if (sim.gunner>=0) {
        assert(sim.gunner<FOES && !sim.enemy[sim.gunner].wait);
        assert(!sim.inbound && !sim.danger && !sim.gun_hit);
    }
    if (sim.inbound) {
        assert(sim.attacker>=0 && sim.attacker<FOES);
        assert(sim.threat<0);
    }
    if (sim.threat>=0) {
        assert(sim.threat<FOES && !sim.enemy[sim.threat].wait);
    }
    for (int i=0;i<FOES;i++) {
        foe_t *a=sim.enemy+i;
        assert(a->hp>=0 && a->hp<=FOE_HP);
        assert(a->missiles>=0 && a->missiles<=(is_f15(i)?2:1));
        assert(a->rounds>=0 && a->rounds<=(is_f15(i)?3:2)*GUN_SALVO);
        assert(a->wait || a->hp);
        assert(abs(a->p.x)<1024*M && abs(a->p.y)<1024*M && abs(a->p.z)<1024*M);
    }
}

static void no_fire(flight_input_t in)
{
    advance(in);
    assert(!sim.kills && !sim.trigger && !sim.muzzle && !sim.remaining);
    for (int i=0;i<FOES;i++) assert(sim.enemy[i].hp==FOE_HP);
}

static void straight_flight(void)
{
    flight_reset();
    int attackers=0,lock=-1,launch=-1;
    for (int n=0;n<3000 && !sim.down;n++) {
        int before=sim.hull;
        no_fire(level);
        if (sim.danger==1) {
            if (!attackers) assert(sim.last_ms==3360);
            lock=n;
            assert(local(sim.plane,sim.enemy[sim.threat].p).z<0);
            printf("foe %d locks at %u ms",sim.threat,(unsigned)sim.last_ms);
        }
        if (sim.inbound==INBOUND_TICKS) {
            if (!attackers) assert(sim.last_ms==5140);
            launch=n;
            assert(lock>=0 && n-lock+1==TAIL_LOCK_TICKS);
            attackers|=1<<sim.attacker;
            printf(", launches at %u ms",(unsigned)sim.last_ms);
        }
        if (sim.gun_aim==1) {
            lock=n;
            assert(local(sim.plane,sim.enemy[sim.gunner].p).z<0);
            printf("foe %d aims at %u ms",sim.gunner,(unsigned)sim.last_ms);
        }
        if (sim.gun_burst==GUN_BURST_TICKS) {
            launch=n;
            assert(lock>=0 && n-lock+1==GUN_AIM_TICKS);
            attackers|=1<<sim.gunner;
            printf(", fires at %u ms",(unsigned)sim.last_ms);
        }
        if (before>sim.hull) {
            if (before==HULL) assert(!sim.gun_hit && sim.last_ms==6940);
            assert(sim.hit && launch>=0 && n-launch==(sim.gun_hit?GUN_BURST_TICKS:INBOUND_TICKS));
            printf(", hits at %u ms, hull %d\n",(unsigned)sim.last_ms,sim.hull);
            launch=lock=-1;
        }
    }
    assert(attackers==(1<<FOES)-1 && sim.down==DOWN_TIME);
    for (int n=0;n<DOWN_TIME;n++) no_fire(level);
    assert(sim.hull==HULL && !sim.down && !sim.hit && !sim.tick);
    assert(!sim.danger && !sim.inbound && sim.threat<0 && sim.gunner<0);
    printf("respawn at %u ms\n",(unsigned)sim.last_ms);
}

static void evade(bool after_launch,bool pitch)
{
    flight_reset();
    int start=0;
    for (int n=0;n<1000 && !sim.evaded;n++) {
        flight_input_t in=level;
        if (!start && (after_launch ? sim.inbound>0 : sim.danger>=TAIL_LOCK_TICKS/3))
            start=(int)sim.last_ms;
        if (start) {
            if (pitch) in.pitch=256;
            else in.bank=-256;
        }
        no_fire(in);
        if (!after_launch) assert(!sim.inbound);
    }
    assert(start && sim.evaded && !sim.danger && !sim.inbound && sim.hull==HULL);
    printf("%s evades %s at %u ms after %u ms\n",pitch?"pitch":"bank",
           after_launch?"missile":"lock",(unsigned)sim.last_ms,(unsigned)sim.last_ms-start);
    for (int n=0;n<1200 && !sim.danger && !sim.gun_aim;n++) no_fire(level);
    assert((sim.danger || sim.gun_aim) && sim.hull==HULL);
}

static void long_flight(void)
{
    flight_reset();
    for (int i=0;i<3000;i++) no_fire((flight_input_t){0});
    puts("no IMU / no key: no shots fired in 60 s");

    flight_reset();
    uint32_t rng=123;
    flight_input_t in=level;
    for (int i=0;i<100000;i++) {
        rng=rng*1664525u+1013904223u;
        if (i%53==0) {
            in.bank=(int)(rng>>23)-256;
            in.pitch=(int)((rng>>14)&511)-256;
            in.rudder=(int)((rng>>5)&511)-256;
            in.gun=(rng&1)!=0;
        }
        in.boost=(rng>>25)==0;
        in.missile=(rng>>26)==1;
        advance(in);
    }
    puts("100000 random control steps passed");
}

int main(void)
{
    straight_flight();
    evade(false,false);
    evade(true,false);
    evade(true,true);
    long_flight();
    return 0;
}
