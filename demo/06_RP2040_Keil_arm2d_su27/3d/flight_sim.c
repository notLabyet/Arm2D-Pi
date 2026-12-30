/* SPDX-License-Identifier: Apache-2.0
 * Chase camera and fixed-rate arcade flight. No floating point on the M0+. */
#include "flight_sim.h"
#include "opposition.h"
#include <string.h>

flight_sim_t sim;
static const int16_t wave_lut[129]={
    0,402,804,1205,1606,2006,2404,2801,3196,3590,3981,4370,
    4756,5139,5520,5897,6270,6639,7005,7366,7723,8076,8423,8765,
    9102,9434,9760,10080,10394,10702,11003,11297,11585,11866,12140,12406,
    12665,12916,13160,13395,13623,13842,14053,14256,14449,14635,14811,14978,
    15137,15286,15426,15557,15679,15791,15893,15986,16069,16143,16207,16261,
    16305,16340,16364,16379,16384,16379,16364,16340,16305,16261,16207,16143,
    16069,15986,15893,15791,15679,15557,15426,15286,15137,14978,14811,14635,
    14449,14256,14053,13842,13623,13395,13160,12916,12665,12406,12140,11866,
    11585,11297,11003,10702,10394,10080,9760,9434,9102,8765,8423,8076,
    7723,7366,7005,6639,6270,5897,5520,5139,4756,4370,3981,3590,
    3196,2801,2404,2006,1606,1205,804,402,0
};
int sine(int angle)
{
    /* Reflect into the positive half before interpolation so opposite
     * control commands give exactly opposite sine values even between knots. */
    unsigned phase=(unsigned)angle&(TURN-1);
    unsigned i=phase&(TURN/2-1),a=i>>6;
    int value=wave_lut[a]+(((wave_lut[a+1]-wave_lut[a])*(int)(i&63)+32)>>6);
    return phase>=TURN/2 ? -value : value;
}

basis_t attitude(int yaw,int pitch,int bank)
{
    int sy=sine(yaw),cy=cosine(yaw),sp=sine(pitch),cp=cosine(pitch);
    int s=sine(bank),c=cosine(bank);
    vec_t r={cy,0,-sy},u={-mul(sy,sp),cp,-mul(cy,sp)};
    return (basis_t){sub(scale(r,c),scale(u,s)),add(scale(u,c),scale(r,s)),
                     {mul(sy,cp),sp,mul(cy,cp)}};
}

static int follow(int x,int goal,int tau)
{
    int d=goal-x;
    return x+(d>0 ? d+tau-1 : d-tau+1)/tau;
}

static void camera(void)
{
    sim.plane=attitude(sim.heading,sim.pitch,sim.bank);
    sim.cam_yaw=(sim.heading-sim.slip)&(TURN-1);
    sim.cam=attitude(sim.cam_yaw,sim.pitch-425-sim.stick_y/4,sim.bank*3/8);
    sim.offset=(vec_t){-sim.slip/7,-286+sim.stick_y/16,24*M+sim.heat/3};
}

void flight_reset(void)
{
    memset(&sim,0,sizeof sim);
    sim.speed=178;
    sim.pos=(vec_t){4096*M,515*M,1060*M};
    sim.tracking=sim.shot=-1;
    camera();
    sim.hull=HULL;
    opposition_reset();
}

static vec_t fly(flight_input_t in)
{
    if (in.valid) sim.unattended=0;
    else if (sim.unattended<100) sim.unattended++;
    int t=(int)(sim.tick&16383u);
    if (!in.valid) {
        int auto_q8=clamp((sim.unattended-50)*6,0,256);
        in.bank=mul(sine(t*37),auto_q8/3);
        in.pitch=mul(sine(t*51),auto_q8/5);
        in.rudder=0;
    }
    int demand=clamp(in.bank,-256,256)*12;
    int pitch=clamp(in.pitch,-256,256)*5;
    /* Ease out of climbs/dives at the altitude envelope. */
    pitch=clamp(pitch,-clamp((sim.pos.y/M-125)*10,0,1280),
                       clamp((1620-sim.pos.y/M)*10,0,1280));
    sim.stick_x=clamp((demand-sim.bank)/7+demand/22,-256,256);
    sim.stick_y=clamp((pitch-sim.pitch)/3+pitch/6,-256,256);
    sim.stick_z=clamp(demand/20+in.rudder,-256,256);
    sim.bank=follow(sim.bank,demand,12);
    sim.pitch=follow(sim.pitch,pitch,11);
    sim.turn_rate=mul(sine(sim.bank),29)+clamp(in.rudder,-256,256)/18;
    sim.heading=(sim.heading+sim.turn_rate)&(TURN-1);
    sim.slip=follow(sim.slip,sim.turn_rate*17+sim.stick_x/3,10);
    sim.heat=follow(sim.heat,sim.boost?256:0,12);
    sim.speed=follow(sim.speed,178+sim.heat*3/8-sim.pitch/42-abs(sim.bank)/240,26);
    camera();
    vec_t dp=scale(sim.plane.f,sim.speed*M/50);
    sim.pos=add(sim.pos,dp);
    sim.pos.x&=8192*M-1;
    sim.pos.z&=8192*M-1;
    sim.pos.y=clamp(sim.pos.y,110*M,1635*M);
    return dp;
}

/* Projectiles live in the same translating world frame as the contacts.
 * Check the entire step, so even fast tracers cannot skip a small target. */
static int contact(vec_t start,vec_t step,int radius)
{
    int closest=-1,best=257;
    int len2=step.x*step.x+step.y*step.y+step.z*step.z;
    for (int i=0;i<FOES;i++) {
        foe_t *a=sim.enemy+i;
        if (a->wait) continue;
        vec_t v=sub(a->p,start);
        if (abs(v.x)>abs(step.x)+radius || abs(v.y)>abs(step.y)+radius ||
            abs(v.z)>abs(step.z)+radius) continue;
        int along=step.x*v.x+step.y*v.y+step.z*v.z;
        int t=along<=0?0:along>=len2?256:along*256/len2;
        if (t>=best) continue;
        vec_t d=sub(v,scale(step,t*64));
        if (d.x*d.x+d.y*d.y+d.z*d.z<=radius*radius) {
            closest=i;
            best=t;
        }
    }
    return closest;
}

static void damage(int i,int amount)
{
    foe_t *a=&sim.enemy[i];
    a->flash=6;
    sim.confirm=8;
    a->hp-=amount;
    if (a->hp>0) return;
    a->hp=0;
    a->wait=100;
    sim.burst=a->p;
    sim.smoke=BURST_TICKS;
    sim.kills=(sim.kills+1)%1000;
    if (sim.threat==i && !sim.inbound) {
        sim.threat=-1;
        sim.danger=0;
    }
    if (sim.gunner==i) {
        sim.gunner=-1;
        sim.gun_aim=sim.gun_burst=0;
    }
    if (sim.tracking==i) {
        sim.tracking=-1;
        sim.lock=0;
    }
    if (sim.shot==i) {
        sim.shot=-1;
        sim.remaining=0;
    }
}

static void cannon(vec_t dp)
{
    if (sim.muzzle) --sim.muzzle;
    if (sim.gun_delay) --sim.gun_delay;
    for (int i=0;i<ROUNDS;i++) {
        round_t *b=&sim.rounds[i];
        if (!b->life) continue;
        vec_t start=sub(b->p,dp);
        int victim=contact(start,b->step,11*M);
        b->p=add(start,b->step);
        --b->life;
        if (victim>=0) {
            b->life=0;
            damage(victim,1);
        }
    }
    bool fire=sim.trigger || sim.pending_gun;
    sim.pending_gun=false;
    if (!fire || sim.gun_delay) return;
    /* The gun sits just outboard of the cockpit. Stagger consecutive
     * streaks slightly so they remain readable at low display rates. */
    round_t *b=&sim.rounds[sim.feed];
    sim.feed=(sim.feed+1)%ROUNDS;
    b->p=world(sim.plane,(vec_t){94,21,221});
    b->step=add(dp,world(sim.plane,(vec_t){sim.feed*3-9,7-sim.feed*2,18*M}));
    b->life=18;
    sim.gun_delay=3;
    sim.muzzle=2;
}

static void acquire(void)
{
    int closest=-1,best=0x7fffffff;
    for (int i=0;i<FOES;i++) {
        if (sim.enemy[i].wait || sim.remaining || sim.cooldown) continue;
        vec_t v=local(sim.plane,sim.enemy[i].p);
        if (v.z<36*M || v.z>445*M || abs(v.x)+abs(v.y)>v.z/4) continue;
        int dx=v.x*FOCAL/v.z,dy=v.y*FOCAL/v.z;
        int err=dx*dx+dy*dy;
        int limit=i==sim.tracking ? 29:23;
        int merit=err-(i==sim.tracking?160:0);
        if (err<limit*limit && merit<best) {
            best=merit;
            closest=i;
        }
    }
    if (closest!=sim.tracking || closest<0) sim.lock=0;
    sim.tracking=closest;
    if (closest>=0 && sim.lock<LOCK_TICKS) ++sim.lock;
}

/* Four hot points fan out from the release pose. The cloud keeps moving
 * independently of the aircraft, including if the gun destroys the parent. */
vec_t flare_position(int point,int age)
{
    int sign=(point&1)?-1:1;
    int x=sign*(M+age*(point<2?68:47));
    int y=age*(point<2?-8:29)-age*age;
    vec_t pos=add(sim.decoy.base,scale(sim.decoy.right,x));
    pos=add(pos,scale(sim.decoy.up,y));
    pos.y-=age*age/2;
    return pos;
}

void missile_divert(int i)
{
    if (i<0 || i>=FOES || sim.shot!=i || !sim.remaining) return;
    foe_t *a=sim.enemy+i;
    sim.decoy.base=sub(a->p,scale(a->basis.f,5*M));
    sim.decoy.drift=scale(a->basis.f,sim.speed*M/80);
    sim.decoy.right=a->basis.r;
    sim.decoy.up=a->basis.u;
    sim.decoy.life=FLARE_TICKS;
    sim.decoy.owner=i;
    sim.shot=-1;
    sim.diverted=1;
}

static void missile(vec_t dp)
{
    if (sim.cooldown) --sim.cooldown;
    if (sim.denied) --sim.denied;
    if (sim.remaining) {
        for (int i=TRAIL-1;i>0;i--) sim.trail[i]=sub(sim.trail[i-1],dp);
        vec_t start=sub(sim.rocket,dp);
        sim.trail[0]=start;
        if (sim.trace<TRAIL) ++sim.trace;
        int n=sim.remaining--;
        if (sim.shot>=0 || sim.diverted) {
            vec_t goal=sim.diverted?flare_position(0,FLARE_TICKS-sim.decoy.life):
                      sim.enemy[sim.shot].p;
            vec_t d=sub(goal,start);
            sim.rocket=add(start,(vec_t){d.x/n,d.y/n,d.z/n});
            if (!sim.remaining) {
                if (!sim.diverted) damage(sim.shot,FOE_HP);
                sim.diverted=0;
            }
        } else {
            sim.rocket=add(start,sim.ballistic);
            int victim=contact(start,sim.ballistic,12*M);
            if (victim>=0) {
                damage(victim,FOE_HP);
                sim.remaining=0;
            }
        }
    }
    acquire();
    if (!sim.pending_missile) return;
    sim.pending_missile=false;
    if (sim.remaining || sim.cooldown) {
        sim.denied=17;
        return;
    }
    sim.shot=sim.lock==LOCK_TICKS?sim.tracking:-1;
    sim.rocket=world(sim.plane,(vec_t){sim.kills&1 ? -244:244,-39,-72});
    sim.trace=0;
    sim.cooldown=RELOAD;
    sim.denied=0;
    if (sim.shot>=0) {
        sim.guided_count=(sim.guided_count+1)&0x3fffffff;
        sim.remaining=19+local(sim.plane,sim.enemy[sim.shot].p).z/(16*M);
    } else {
        sim.ballistic=add(dp,scale(sim.plane.f,14*M));
        sim.remaining=32;
    }
    sim.tracking=-1;
    sim.lock=0;
}

static void fight(vec_t dp)
{
    if (sim.hit) --sim.hit;
    if (sim.confirm) --sim.confirm;
    if (sim.smoke) {
        sim.burst=sub(sim.burst,dp);
        --sim.smoke;
    }
    for (int i=0;i<FOES;i++)
        if (sim.enemy[i].flash) --sim.enemy[i].flash;
    if (sim.decoy.life) {
        --sim.decoy.life;
        sim.decoy.base=add(sub(sim.decoy.base,dp),sim.decoy.drift);
    }
    if (opposition_tick(dp) && !sim.hit) {
        sim.hit=HIT_TIME;
        sim.hit_by_gun=sim.gun_hit;
        if (--sim.hull==0) {
            sim.down=DOWN_TIME;
            sim.trigger=sim.pending_gun=sim.pending_missile=false;
            return;
        }
    }
    cannon(dp);
    missile(dp);
}

void flight_advance(uint32_t ms,flight_input_t in)
{
    if (!sim.down) {
        if (in.boost) sim.boost=!sim.boost;
        sim.trigger=in.gun;
        /* One event, even if a frame spans several simulation ticks or none. */
        sim.pending_gun|=in.gun;
        sim.pending_missile|=in.missile;
    }
    sim.has_imu=in.valid;
    if (ms-sim.last_ms>240) sim.last_ms=ms-240;
    while (ms-sim.last_ms>=STEP_MS) {
        sim.last_ms+=STEP_MS;
        ++sim.tick;
        if (!sim.down) {
            fight(fly(in));
            /* Recoil moves the camera only. Leave the player's attitude,
             * flight path and weapon aim in world coordinates unchanged. */
            int age=HIT_TIME-sim.hit;
            if (age<16 && !sim.down) {
                int strength=(16-age)*(sim.hit_by_gun?2:4);
                sim.offset.x+=mul(cosine(age*5671),strength);
                sim.offset.y+=mul(sine(age*7187+2952),strength);
                sim.cam=attitude(sim.cam_yaw,sim.pitch-425-sim.stick_y/4,
                             sim.bank*3/8+mul(sine(age*3983+3020),strength*2));
            }
        } else if (--sim.down==0) {
            uint32_t now=sim.last_ms;
            flight_reset();
            sim.last_ms=now;
            sim.has_imu=in.valid;
        } else if (sim.hit) --sim.hit;
    }
}
