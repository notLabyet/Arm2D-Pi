/* SPDX-License-Identifier: Apache-2.0 */
#ifndef FLIGHT_SIM_H
#define FLIGHT_SIM_H
#include "su27.h"
#include <stdlib.h>

/* X right, Y up, Z forward. Positions in 1/64 m, angles in 1/16384 turn,
 * axes and rotation coefficients in Q14. Camera vectors are column bases. */
enum { M=64, ONE=16384, TURN=16384, FOCAL=188, CX=120, CY=120,
       STEP_MS=20, LOCK_TICKS=23, BURST_TICKS=42, TRAIL=12,
       ROUNDS=7, FOE_HP=5, HULL=3, RELOAD=58, DOWN_TIME=105, HIT_TIME=52 };
typedef struct { int x,y,z; } vec_t;
typedef struct { vec_t r,u,f; } basis_t;
typedef struct { int x,y; } pixel_t;
typedef struct {
    vec_t p;
    basis_t basis;
    int heading, bank, phase, age, wait, generation, lost;
    int hp, flash;
    int flares,flare_cd,flare_time;
    int missiles,rounds;
} foe_t;

typedef struct {
    vec_t p,step;
    int life;
} round_t;

typedef struct {
    uint32_t last_ms, tick;
    int bank,pitch,heading,slip,turn_rate,stick_x,stick_y,stick_z;
    int speed,heat,kills,unattended;
    bool boost, has_imu;
    vec_t pos;                        /* X,Z wrap at the map boundary */
    basis_t plane,cam;
    int cam_yaw;
    vec_t offset;                     /* plane origin in camera coordinates */
    foe_t enemy[FOES];
    int tracking,lock,shot,remaining,cooldown;
    vec_t rocket,trail[TRAIL];
    int trace;
    int diverted,guided_count;
    struct {
        vec_t base,drift,right,up;
        int life,owner;
    } decoy;
    vec_t burst;
    int smoke;
    int hull,hit,down;
    round_t rounds[ROUNDS];
    int gun_delay,muzzle,feed,confirm,denied;
    bool trigger,pending_gun,pending_missile;
    vec_t ballistic;
    int threat,danger,inbound,evaded,attacker;
    vec_t hostile;
    int gunner,gun_aim,gun_burst;
    bool gun_hit,hit_by_gun;
} flight_sim_t;

extern flight_sim_t sim;
enum { FLARE_TICKS=45, FLARE_POINTS=4 };
static inline bool is_f15(int i) { return i==1; }
void missile_divert(int i);
vec_t flare_position(int point,int age);
static inline int pursuer(void) {
    return sim.inbound ? sim.attacker : sim.gunner>=0 ? sim.gunner : sim.threat;
}
int sine(int angle);
static inline int cosine(int angle) { return sine(angle+TURN/4); }
static inline int clamp(int x,int a,int b) { return x<a?a:x>b?b:x; }
static inline int mul(int a,int b) { return (a*b+8192)>>14; }
static inline vec_t add(vec_t a,vec_t b) { return (vec_t){a.x+b.x,a.y+b.y,a.z+b.z}; }
static inline vec_t sub(vec_t a,vec_t b) { return (vec_t){a.x-b.x,a.y-b.y,a.z-b.z}; }
static inline vec_t scale(vec_t a,int s) { return (vec_t){mul(a.x,s),mul(a.y,s),mul(a.z,s)}; }
static inline int dot(vec_t a, vec_t b) {
    return (a.x*b.x+a.y*b.y+a.z*b.z+8192)>>14;
}
static inline vec_t local(basis_t b,vec_t v) {
    return (vec_t){dot(b.r,v),dot(b.u,v),dot(b.f,v)};
}
static inline vec_t world(basis_t b,vec_t v) {
    return add(add(scale(b.r,v.x),scale(b.u,v.y)),scale(b.f,v.z));
}
static inline vec_t view(vec_t relative) {
    return add(sim.offset,local(sim.cam,relative));
}
static inline pixel_t screen(vec_t v) {
    int z=v.z<3*M ? 3*M:v.z;
    return (pixel_t){CX+v.x*FOCAL/z,CY-v.y*FOCAL/z};
}
basis_t attitude(int yaw,int pitch,int bank);
void flight_advance(uint32_t ms,flight_input_t in);
#endif
