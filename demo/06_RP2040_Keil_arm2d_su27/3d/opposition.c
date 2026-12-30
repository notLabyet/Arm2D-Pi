/* SPDX-License-Identifier: Apache-2.0
 * Arcade opponents. One flies a flanking pass while the other two weave
 * ahead. A successful attack or a forced break rotates the attacking role. */
#include "opposition.h"

typedef enum { WEAVE, FLANK, PURSUE, PASS } pass_mode_t;
typedef struct {
    pass_mode_t mode;
    int pitch, speed, side, dodge;
} pilot_t;

static pilot_t pilots[FOES];
static int hunter, next_hunter, delay, pass_age;
static int break_time, launch_pitch, protected_shot;
static int aim_pitch;
static bool wide;

static void spawn(int i,bool replacement)
{
    foe_t *a=sim.enemy+i;
    int n=a->generation;
    int side=((i+n)&1)?-1:1;
    int x=n ? side*(65+i*12) : i==0?0:i==1?-63:21;
    int y=n ? (n*31+i*23)%61-30 : i==0?0:i==1?26:7;
    int z=n ? 221+27*i+13*(n%4) : i==0?154:i==1?134:27;
    basis_t flat=attitude(sim.heading,sim.pitch,0);
    /* Returning from outside the arena neither repairs nor rearms a jet. */
    int racks=is_f15(i)?2:1;
    *a=(foe_t){
        .p=world(flat,(vec_t){x*M,y*M,z*M}),
        .heading=sim.heading,.bank=-side*(i?1020:590),
        .phase=(i*5287+n*2903)&(TURN-1),
        .hp=replacement?FOE_HP:a->hp,.generation=(n+1)%16384,
        .missiles=replacement?racks:a->missiles,
        .rounds=replacement?(racks+1)*GUN_SALVO:a->rounds,
        .flares=replacement?racks:a->flares,
        .flare_cd=replacement?0:a->flare_cd,
    };
    a->basis=attitude(a->heading,sim.pitch,a->bank);
    pilots[i]=(pilot_t){.mode=WEAVE,.pitch=sim.pitch,.speed=sim.speed,.side=side};
}

void opposition_reset(void)
{
    hunter=sim.threat=sim.gunner=-1;
    sim.gun_aim=sim.gun_burst=0;
    sim.gun_hit=false;
    protected_shot=-1;
    next_hunter=1;
    delay=pass_age=break_time=0;
    sim.inbound=sim.evaded=sim.danger=0;
    for (int i=0;i<FOES;i++) {
        sim.enemy[i].generation=0;
        spawn(i,true);
    }
}

static void break_off(int cooldown)
{
    if (hunter>=0) pilots[hunter].mode=PASS;
    sim.threat=sim.gunner=hunter=-1;
    sim.gun_aim=sim.gun_burst=0;
    sim.danger=break_time=0;
    delay=cooldown;
}

static void select_hunter(void)
{
    if (hunter>=0 || sim.inbound) return;
    if (delay) {
        --delay;
        return;
    }
    for (int k=0;k<FOES;k++) {
        int i=(k+next_hunter)%FOES;
        foe_t *a=sim.enemy+i;
        if (a->wait || sim.shot==i || (!i && a->age<80)) continue;
        if (!a->missiles && a->rounds<GUN_SALVO) continue;
        hunter=i;
        next_hunter=(i+1)%FOES;
        pilots[i].mode=FLANK;
        pilots[i].side=dot(sim.plane.r,a->p)<0?-1:1;
        pass_age=0;
        break;
    }
}

/* The right wingman opens with one close pass. Other pilots prefer a
 * missile until their racks are empty. Unarmed jets remain gun targets. */
static bool close_pass(int i)
{
    foe_t *a=sim.enemy+i;
    return sim.gunner==i || !a->missiles || (i==2 && a->rounds==2*GUN_SALVO);
}

/* Pick a moving goal in the player's unbanked frame. These are requests
 * for the turn controller, never positions assigned to the rendered mesh. */
static vec_t goal(int i,vec_t here)
{
    foe_t *a=sim.enemy+i;
    pilot_t *p=pilots+i;
    int s=p->side;
    if (p->mode==FLANK && here.z < -49*M) p->mode=PURSUE;
    if (p->mode==PASS && here.z > 92*M) p->mode=WEAVE;
    switch (p->mode) {
    case FLANK:  return (vec_t){s*(77+9*i),26-17*i,-162};
    case PURSUE:
        if (close_pass(i)) return (vec_t){mul(sine(a->phase),8),s*4,-84};
        return (vec_t){mul(sine(a->phase),13),s*6,-127-i*13};
    case PASS:
        /* Overtake alongside before peeling away. The close pass gives a
         * useful gun window and shows the pursuer back in the main view. */
        if (here.z<18*M) return (vec_t){-s*14,8,205};
        return (vec_t){-s*82,22,205};
    default: break;
    }
    if (a->flash || sim.shot==i) p->dodge=38;
    if (p->dodge) {
        --p->dodge;
        return (vec_t){s*124,-s*48,195};
    }
    return (vec_t){mul(sine(a->phase),i?95:52),
                   mul(cosine(2*a->phase+i*567),i?34:17),
                   141+36*i+mul(sine(a->phase+1580),32)};
}

static void move(int i,basis_t level,vec_t dp)
{
    foe_t *a=sim.enemy+i;
    pilot_t *p=pilots+i;
    if (a->flare_cd) --a->flare_cd;
    if (a->flare_time) --a->flare_time;
    if (a->wait) {
        if (--a->wait==0) spawn(i,a->hp==0);
        return;
    }
    if (a->age<32767) a->age++;
    a->phase=(a->phase+34+11*i)&(TURN-1);
    /* Brief straight first pass for an immediately accessible gun target. */
    if (i || a->generation!=1 || a->age>75) {
        vec_t pos=local(level,a->p), dest=goal(i,pos);
        int yaw=sim.heading+clamp((dest.x-pos.x/M)*15,-2050,2050);
        int pitch=sim.pitch+clamp((dest.y-pos.y/M)*15,-970,970);
        int speed=clamp(sim.speed+dest.z-pos.z/M,83,is_f15(i)?356:343);
        /* A narrow maximum turn rate gives a hard bank time to shake a tail.
         * Faster recovery turns bring a missed pass back into view. */
        int rate=p->mode==PURSUE ? 18:(is_f15(i)?42:47);
        int error=((yaw-a->heading+TURN/2)&(TURN-1))-TURN/2;
        int turn=clamp(error/7,-rate,rate);
        if (sim.pos.y+a->p.y<95*M) pitch=950;
        p->pitch+=clamp(clamp(pitch,-1750,1750)-p->pitch,-27,27);
        p->speed+=clamp(speed-p->speed,-4,4);
        a->heading=(a->heading+turn)&(TURN-1);
        a->bank+=clamp(52*turn-a->bank,-130,130);
    }
    a->basis=attitude(a->heading,p->pitch,a->bank);
    a->p=add(a->p,sub(scale(a->basis.f,p->speed*M/50),dp));
    if (a->p.y<55*M-sim.pos.y) a->p.y=55*M-sim.pos.y;
    /* Recycle only a distant handoff outside the engagement. A confirmed
     * player missile keeps its target until impact, even through a flyby. */
    if (i!=sim.shot && (abs(a->p.x)>630*M || abs(a->p.y)>500*M ||
                        abs(a->p.z)>630*M)) a->wait=21+i*9;
}

static void defend(void)
{
    int i=sim.shot;
    if (i<0 || sim.guided_count==protected_shot) return;
    foe_t *a=sim.enemy+i;
    /* Check once per guided shot, before missile() advances the reload
     * clock. A short flight leaves too little time for a response. */
    int reaction=is_f15(i)?10:12;
    if (sim.cooldown!=RELOAD-reaction || sim.remaining<16 ||
        sim.tick<=100u+(unsigned)reaction || a->age<30+reaction ||
        a->wait || !a->flares || a->flare_cd || a->flash ||
        sim.pos.y+a->p.y<115*M) return;
    --a->flares;
    a->flare_cd=FLARE_COOLDOWN;
    a->flare_time=FLARE_TICKS;
    /* The following guided shot gets through, even against another foe. */
    protected_shot=(sim.guided_count+1)&0x3fffffff;
    missile_divert(i);
    if (hunter==i) break_off(40);
    pilots[i].mode=WEAVE;
    pilots[i].dodge=50;
}

static bool incoming(void)
{
    /* A held break turn or substantial change in pitch wins the dodge.
     * Boost shortens the required hold but does not evade on its own. */
    if (abs(sim.turn_rate)>=20 || abs(sim.pitch-launch_pitch)>560)
        break_time+=sim.heat>150?2:1;
    else break_time=clamp(break_time-2,0,24);
    if (break_time>=24) {
        sim.inbound=0;
        sim.evaded=50;
        return false;
    }
    /* Contract the icon's offset in the same moving frame as the radar. */
    int n=sim.inbound--;
    sim.hostile=sub(sim.hostile,scale(sim.hostile,ONE/n));
    return !sim.inbound;
}

static bool strafe(foe_t *a,bool aligned)
{
    /* A change of course before the burst cancels the shot. After the
     * trigger is pulled, the whole salvo is spent even if it goes wide. */
    bool steady=aligned && abs(sim.turn_rate)<17;
    if (!sim.gun_aim) {
        if (!steady) return false;
        sim.gunner=hunter;
        aim_pitch=sim.pitch;
        wide=false;
    }
    if (!steady || abs(sim.pitch-aim_pitch)>430) wide=true;
    if (sim.gun_burst) {
        if (--sim.gun_burst) return false;
        sim.gun_hit=!wide;
    } else if (!wide) {
        if (++sim.gun_aim==GUN_AIM_TICKS) {
            sim.gun_burst=GUN_BURST_TICKS;
            a->rounds-=GUN_SALVO;
        }
        return false;
    }
    if (wide) sim.evaded=50;
    break_off(GUN_COOLDOWN);
    return sim.gun_hit;
}

bool opposition_tick(vec_t dp)
{
    sim.gun_hit=false;
    if (sim.evaded) --sim.evaded;
    select_hunter();
    basis_t level=attitude(sim.heading,sim.pitch,0);
    for (int i=0;i<FOES;i++) move(i,level,dp);
    defend();
    if (sim.inbound) return incoming();
    if (hunter<0) return false;
    foe_t *a=sim.enemy+hunter;
    if (a->wait || ++pass_age>470) {
        break_off(24);
        return false;
    }
    if (pilots[hunter].mode!=PURSUE) return false;
    vec_t v=local(level,a->p);
    int rear=-v.z;
    int miss=abs(v.x)+abs(v.y);
    bool facing=-dot(a->basis.f,a->p)>rear*9/10;
    if (close_pass(hunter)) {
        bool aligned=rear>35*M && rear<126*M && miss<rear/3 && facing;
        return strafe(a,aligned);
    }
    bool on_tail=rear>54*M && rear<280*M && miss<rear/2 && facing;
    if (a->missiles && on_tail && abs(sim.turn_rate)<20) {
        sim.threat=hunter;
        if (++sim.danger==TAIL_LOCK_TICKS) {
            --a->missiles;
            sim.hostile=a->p;
            sim.attacker=hunter;
            sim.inbound=INBOUND_TICKS;
            launch_pitch=sim.pitch;
            break_off(26);
        }
    } else if (sim.danger) {
        sim.danger=clamp(sim.danger-5,0,TAIL_LOCK_TICKS);
        if (!sim.danger) {
            sim.evaded=50;
            break_off(40);
        }
    }
    return false;
}
