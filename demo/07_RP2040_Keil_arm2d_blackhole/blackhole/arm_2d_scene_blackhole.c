/* Palm black hole: advected accretion trails and a stylized lensing silhouette.
 * All effect code and the Arm-2D generic loader live in this scene file.
 * Scene/loader lifecycle follows Arm's gas_gauge and generic-loader examples.
 * SPDX-License-Identifier: Apache-2.0
 */
/*============================ INCLUDES ======================================*/
#ifndef BLACKHOLE_HOST_TEST
#   define __GENERIC_LOADER_INHERIT__
#   define __USER_SCENE_BLACKHOLE_IMPLEMENT__
#   include "arm_2d_scene_blackhole.h"
#   include "qmi8658_motion.h"
#   include "../platform/platform.h"
#   include "pico/platform.h"
#   define BLACKHOLE_HOT(name) __no_inline_not_in_flash_func(name)
#else
#   define BLACKHOLE_HOT(name) name
#endif
#include "power_key_service.h"
#include "flip_rp2040_q16.h"
#include <stdint.h>
#include <stdbool.h>
#include <string.h>

/*============================ MACROS ========================================*/
#define BLACKHOLE_W 320
#define BLACKHOLE_H 240
#define BLACKHOLE_LEFT ((BLACKHOLE_W-BLACKHOLE_H)/2)
#define BLACKHOLE_RIGHT (BLACKHOLE_LEFT+BLACKHOLE_H)
#define BLACKHOLE_FW 162
#define BLACKHOLE_FH 122
#define BLACKHOLE_PARTICLES 256
#define BLACKHOLE_CHARGE_MS 2000
#define BLACKHOLE_RAYS 8
#define BLACKHOLE_RAY_POINTS 49
#define BLACKHOLE_RAY_SAMPLE_MS 20
#define BLACKHOLE_RAY_HOLD_MS 180
#define BLACKHOLE_RAY_IN_MS 1200
#define BLACKHOLE_RAY_ORBIT_MS 1100
#define BLACKHOLE_RAY_TAIL_MS ((BLACKHOLE_RAY_POINTS-1)*BLACKHOLE_RAY_SAMPLE_MS)
#define BLACKHOLE_CX (160 * 256)
#define BLACKHOLE_CY (120 * 256)

/*============================ TYPES =========================================*/
typedef struct blackhole_particle_t {
    int32_t radius; /* disk-plane cells, Q8 */
    uint16_t phase;
    uint8_t drift, brightness;
} blackhole_particle_t;
typedef struct blackhole_ray_t {
    uint16_t age, entry;
    uint8_t power;
} blackhole_ray_t;
typedef struct blackhole_ray_point_t {
    int16_t x,y; /* screen pixels, Q4 */
    uint16_t colour;
} blackhole_ray_point_t;
typedef struct blackhole_state_t {
    uint16_t field[2][BLACKHOLE_FW * BLACKHOLE_FH];
    blackhole_particle_t particles[BLACKHOLE_PARTICLES];
    uint16_t palette[256], profile[192];
    uint32_t last_update, release_age, rng;
    int32_t cx, cy, charge, release_strength, flare, flow_q16;
    int32_t roll, squash, view_sin, view_cos, inverse_y;
    int32_t turn, pull, decay, step_ms;
    int16_t shear;
    uint16_t phase;
    uint8_t bank;
    blackhole_ray_t rays[BLACKHOLE_RAYS];
    blackhole_ray_point_t ray_points[BLACKHOLE_RAYS][BLACKHOLE_RAY_POINTS];
    uint32_t ray_rng;
    uint16_t ray_emit_ms, captured_rays;
    bool ray_emitting;
    uint16_t shutdown_ms;
} blackhole_state_t;
static blackhole_state_t s_tBlackhole;
volatile uint32_t g_blackhole_multicore_enabled = 1;
/* RAM-only A/B control for MKLink; no performance overlay or extra framebuffer. */
volatile uint32_t g_blackhole_raster_culling_enabled = 1;

static const uint16_t s_hwBlackholeRadialMap[192]={
#include "blackhole_radial_map.inc"
};
#include "blackhole_filaments.inc"
#include "blackhole_optics.inc"

static const int16_t s_nBlackholeSine[65] = {
    0, 402, 804, 1205, 1606, 2006, 2404, 2801, 3196, 3590, 3981, 4370, 4756, 5139, 5520, 5897, 6270, 6639, 7005, 7366, 7723, 8076, 8423, 8765, 9102, 9434, 9760, 10080, 10394, 10702, 11003, 11297, 11585, 11866, 12140, 12406, 12665, 12916, 13160, 13395, 13623, 13842, 14053, 14256, 14449, 14635, 14811, 14978, 15137, 15286, 15426, 15557, 15679, 15791, 15893, 15986, 16069, 16143, 16207, 16261, 16305, 16340, 16364, 16379, 16384
};

/*============================ EFFECT ========================================*/
static int32_t blackhole_clamp(int32_t x, int32_t lo, int32_t hi)
{
    return x < lo ? lo : x > hi ? hi : x;
}
static int32_t blackhole_abs(int32_t x) { return x < 0 ? -x : x; }
static int32_t blackhole_sin_index(unsigned index)
{
    index &= 255u;
    unsigned quadrant = index >> 6, offset = index & 63u;
    int32_t value = s_nBlackholeSine[(quadrant & 1u) ? 64u-offset : offset];
    return quadrant >= 2u ? -value : value;
}
static int32_t blackhole_sin(uint16_t phase)
{
    unsigned index = phase >> 8, fraction = phase & 255u;
    int32_t a = blackhole_sin_index(index), b = blackhole_sin_index(index+1);
    return a + ((b-a)*(int32_t)fraction >> 8);
}
static uint32_t blackhole_random(void)
{
    uint32_t x = s_tBlackhole.rng;
    x ^= x << 13; x ^= x >> 17; x ^= x << 5;
    return s_tBlackhole.rng = x;
}
static uint16_t blackhole_rgb(unsigned r, unsigned g, unsigned b)
{
    if (r > 255) r = 255;
    if (g > 255) g = 255;
    if (b > 255) b = 255;
    return (uint16_t)(((r >> 3) << 11) | ((g >> 2) << 5) | (b >> 3));
}
static void blackhole_init(uint32_t now)
{
    memset(&s_tBlackhole,0,sizeof(s_tBlackhole));
    s_tBlackhole.cx=BLACKHOLE_CX;s_tBlackhole.cy=BLACKHOLE_CY;
    s_tBlackhole.last_update=now;s_tBlackhole.release_age=2000;
    s_tBlackhole.rng=0x97a6f145u;
    s_tBlackhole.ray_rng=0x43d79021u;
    s_tBlackhole.squash=190;s_tBlackhole.inverse_y=104448/190;
    s_tBlackhole.view_cos=16384;
    for(unsigned i=0;i<192;i++) {
        int r2=(int)i*16;
        int inner=blackhole_clamp((r2-13*13)*16,0,1024);
        int outer=blackhole_clamp((53*53-r2)*2,0,1024);
        s_tBlackhole.profile[i]=(uint16_t)(inner*outer>>10);
    }
    for(int y=1;y<BLACKHOLE_FH-1;y++)for(int x=1;x<BLACKHOLE_FW-1;x++) {
        int dx=x-81,dy=y-61,r2=dx*dx+dy*dy;
        if(r2<54*54) {
            unsigned value=(8000u+(blackhole_random()&8191u))*s_tBlackhole.profile[r2>>4]>>10;
            s_tBlackhole.field[0][y*BLACKHOLE_FW+x]=(uint16_t)value;
        }
    }
    for(unsigned i=0;i<BLACKHOLE_PARTICLES;i++) {
        blackhole_particle_t *p=&s_tBlackhole.particles[i];
        p->radius=(14+(int)(blackhole_random()%39))*256;
        p->phase=(uint16_t)blackhole_random();
        p->drift=(uint8_t)(15+blackhole_random()%20);
        p->brightness=(uint8_t)(110+blackhole_random()%146);
    }
    static const uint8_t stops[][3]={
        {0,0,0},{31,11,19},{84,29,26},{159,58,28},{224,99,37},
        {254,153,71},{255,199,123},{255,226,179},{255,244,218},
        {255,252,238},{255,255,255},
    };
    for(unsigned i=0;i<256;i++) {
        unsigned position=i*10,k=position/255,t=position%255,next=k<10?k+1:k;
        s_tBlackhole.palette[i]=blackhole_rgb(
            (stops[k][0]*(255-t)+stops[next][0]*t)/255,
            (stops[k][1]*(255-t)+stops[next][1]*t)/255,
            (stops[k][2]*(255-t)+stops[next][2]*t)/255);
    }
}
static void BLACKHOLE_HOT(blackhole_advect_rows)(void *context,int16_t first,
                                                int16_t end,uint8_t colour)
{
    (void)context;(void)colour;
    const uint16_t *old=s_tBlackhole.field[s_tBlackhole.bank];
    uint16_t *next=s_tBlackhole.field[s_tBlackhole.bank^1];
    for(int y=first;y<end;y++)for(int x=1;x<BLACKHOLE_FW-1;x++) {
        int c=y*BLACKHOLE_FW+x,dx=(x-81)*256,dy=(y-61)*256;
        int r2=((x-81)*(x-81)+(y-61)*(y-61));
        if(r2<11*11 || r2>54*54) {next[c]=0;continue;}
        int turn=s_tBlackhole.turn+blackhole_clamp(2800-r2,0,2800)*s_tBlackhole.step_ms/768;
        /* Backtrace an inward spiral: the outer sample feeds the inner pixel. */
        int px=x*256+((dx*s_tBlackhole.pull+dy*turn)>>12);
        int py=y*256+((dy*s_tBlackhole.pull-dx*turn)>>12);
        px=blackhole_clamp(px,256,(BLACKHOLE_FW-2)*256);
        py=blackhole_clamp(py,256,(BLACKHOLE_FH-2)*256);
        int index=(py>>8)*BLACKHOLE_FW+(px>>8);
        unsigned fx=(unsigned)px&255u,fy=(unsigned)py&255u;
        uint32_t a=(old[index]*(256u-fx)+old[index+1]*fx)>>8;
        uint32_t b=(old[index+BLACKHOLE_FW]*(256u-fx)+old[index+BLACKHOLE_FW+1]*fx)>>8;
        uint32_t value=(a*(256u-fy)+b*fy)>>8;
        next[c]=(uint16_t)(value*(unsigned)s_tBlackhole.decay>>10);
    }
}
static void blackhole_splat(int32_t px, int32_t py, uint32_t strength)
{
    int x = px>>8, y = py>>8;
    if (x < 1 || x >= BLACKHOLE_FW-2 || y < 1 || y >= BLACKHOLE_FH-2) return;
    unsigned fx=(unsigned)px&255u, fy=(unsigned)py&255u;
    unsigned weights[4]={(256-fx)*(256-fy),fx*(256-fy),(256-fx)*fy,fx*fy};
    unsigned offsets[4]={0,1,BLACKHOLE_FW,BLACKHOLE_FW+1};
    uint16_t *field = s_tBlackhole.field[s_tBlackhole.bank]+y*BLACKHOLE_FW+x;
    for (unsigned i=0;i<4;i++) {
        unsigned value = field[offsets[i]] + ((strength*weights[i])>>16);
        field[offsets[i]] = (uint16_t)(value>65535u?65535u:value);
    }
}

/* Artistic capture path, not a physical photon integrator. The straight
 * incoming line is tangent to radius 50. A shrinking orbit takes over
 * with a matching tangent and increasing angular speed. Only trail
 * vertices use this function; it does not run per background pixel. */
static void blackhole_ray_position(const blackhole_ray_t *ray,int age,
                                    int *x,int *y,int *radius)
{
    int angle=ray->entry;
    if(age<BLACKHOLE_RAY_IN_MS) {
        int distance=224*256*(BLACKHOLE_RAY_IN_MS-age)/BLACKHOLE_RAY_IN_MS;
        int c=blackhole_sin((uint16_t)(angle+16384)),s=blackhole_sin((uint16_t)angle);
        *x=(50*256*c+distance*s)>>14;
        *y=(50*256*s-distance*c)>>14;
        *radius=50*256;
    } else {
        int t=blackhole_clamp((age-BLACKHOLE_RAY_IN_MS)*4096/BLACKHOLE_RAY_ORBIT_MS,0,4096);
        int square=t*t>>12;
        *radius=50*256-(23*256*square>>12);
        angle+=(86016*(t+square))>>13;
        *x=(*radius*blackhole_sin((uint16_t)(angle+16384)))>>14;
        *y=(*radius*blackhole_sin((uint16_t)angle))>>14;
    }
}
static void blackhole_update_rays(unsigned elapsed,bool emitting)
{
    unsigned dt=elapsed>250?250:elapsed;
    for(unsigned i=0;i<BLACKHOLE_RAYS;i++) {
        blackhole_ray_t *ray=&s_tBlackhole.rays[i];
        if(!ray->age)continue;
        unsigned age=ray->age+dt;
        if(ray->age<BLACKHOLE_RAY_IN_MS+BLACKHOLE_RAY_ORBIT_MS
           && age>=BLACKHOLE_RAY_IN_MS+BLACKHOLE_RAY_ORBIT_MS) {
            /* Captured light feeds a small patch of the inner advected disk. */
            uint16_t phase=(uint16_t)(ray->entry+86016-s_tBlackhole.roll);
            blackhole_splat(81*256+((22*256*blackhole_sin((uint16_t)(phase+16384)))>>14),
                            61*256+((22*256*blackhole_sin(phase))>>14),30000u);
            s_tBlackhole.captured_rays++;
        }
        ray->age=age>=BLACKHOLE_RAY_IN_MS+BLACKHOLE_RAY_ORBIT_MS+BLACKHOLE_RAY_TAIL_MS
                 ?0:(uint16_t)age;
    }
    unsigned interval=260u-(unsigned)(s_tBlackhole.flow_q16>>8)/2u;
    if(emitting) {
        s_tBlackhole.ray_emit_ms=(uint16_t)(s_tBlackhole.ray_emitting
            ?s_tBlackhole.ray_emit_ms+dt:interval);
        if(s_tBlackhole.ray_emit_ms>=interval) {
            for(unsigned i=0;i<BLACKHOLE_RAYS;i++)if(!s_tBlackhole.rays[i].age) {
                uint32_t r=s_tBlackhole.ray_rng;
                r^=r<<13;r^=r>>17;r^=r<<5;s_tBlackhole.ray_rng=r;
                s_tBlackhole.rays[i]=(blackhole_ray_t){
                    .age=1,.entry=(uint16_t)r,.power=(uint8_t)(150u+(r>>24)%50u)};
                break;
            }
            s_tBlackhole.ray_emit_ms=0;
        }
    } else s_tBlackhole.ray_emit_ms=0;
    s_tBlackhole.ray_emitting=emitting;
    for(unsigned i=0;i<BLACKHOLE_RAYS;i++)for(unsigned j=0;j<BLACKHOLE_RAY_POINTS;j++) {
        blackhole_ray_point_t *point=&s_tBlackhole.ray_points[i][j];
        const blackhole_ray_t *ray=&s_tBlackhole.rays[i];
        int age=(int)ray->age-(int)j*BLACKHOLE_RAY_SAMPLE_MS,x,y,radius;
        *point=(blackhole_ray_point_t){0};
        if(!ray->age || age<1 || age>=BLACKHOLE_RAY_IN_MS+BLACKHOLE_RAY_ORBIT_MS)continue;
        blackhole_ray_position(ray,age,&x,&y,&radius);
        /* A smooth 960 ms history stays visible after the head is captured.
         * Each older section fades in place while the rest keeps flowing in. */
        int remaining=(BLACKHOLE_RAY_POINTS-1-(int)j)*256/(BLACKHOLE_RAY_POINTS-1);
        int envelope=remaining*remaining*(768-2*remaining)>>16;
        int light=(ray->power+blackhole_clamp((50*256-radius)/96,0,48))*envelope>>8;
        /* Fade into the circular shadow; no line crosses the core. */
        light=light*blackhole_clamp((radius-BLACKHOLE_SHADOW_RADIUS*256)/4,0,256)>>8;
        point->x=(int16_t)((s_tBlackhole.cx+x)>>4);
        point->y=(int16_t)((s_tBlackhole.cy+y)>>4);
        point->colour=s_tBlackhole.palette[blackhole_clamp(light,0,255)];
    }
}

/* Cached IMU and debounced key input only; no automatic activation timer. */
static void blackhole_update(uint32_t now,int16_t gx,int16_t gy,
                             bool pressed,uint16_t held_ms,uint16_t released_ms)
{
    uint32_t elapsed=now-s_tBlackhole.last_update;
    if(released_ms) {
        s_tBlackhole.release_age=0;
        s_tBlackhole.release_strength=blackhole_clamp((int)released_ms*256/BLACKHOLE_CHARGE_MS,72,256);
        s_tBlackhole.charge=0;
    }
    if(elapsed<16)return;
    s_tBlackhole.last_update=now;
    int dt=(int)(elapsed>50?50:elapsed);
    if(s_tBlackhole.release_age<2000)s_tBlackhole.release_age+=(unsigned)dt;
    s_tBlackhole.charge=pressed?blackhole_clamp((int)held_ms*256/BLACKHOLE_CHARGE_MS,0,256):0;
    /* Smooth the supply ramp without losing fractional steps. */
    int flow_target=s_tBlackhole.charge*256;
    s_tBlackhole.flow_q16+=(flow_target-s_tBlackhole.flow_q16)*dt/450;
    if(blackhole_abs(flow_target-s_tBlackhole.flow_q16)<128)s_tBlackhole.flow_q16=flow_target;
    /* Hold intensity now controls external light supply. Keep ambient
     * rotation slow and release free of a whole-disk flash. */
    s_tBlackhole.flare=0;
    s_tBlackhole.phase=(uint16_t)(s_tBlackhole.phase+dt*5);
    /* A bounded angular shear keeps the texture continuous at phase wrap. */
    s_tBlackhole.shear=(int16_t)(blackhole_sin(s_tBlackhole.phase)>>7);
    s_tBlackhole.cx+=(BLACKHOLE_CX+(int)gx/16-s_tBlackhole.cx)*dt/300;
    s_tBlackhole.cy+=(BLACKHOLE_CY+(int)gy/24-s_tBlackhole.cy)*dt/300;
    s_tBlackhole.roll+=((int)gx/10-s_tBlackhole.roll)*dt/350;
    int squash=blackhole_clamp(190+(int)gy/220,100,320);
    s_tBlackhole.squash+=(squash-s_tBlackhole.squash)*dt/350;
    s_tBlackhole.view_sin=blackhole_sin((uint16_t)s_tBlackhole.roll);
    s_tBlackhole.view_cos=blackhole_sin((uint16_t)(s_tBlackhole.roll+16384));
    s_tBlackhole.inverse_y=104448/s_tBlackhole.squash;
    s_tBlackhole.turn=22*dt/32;
    s_tBlackhole.pull=8*dt/32;
    s_tBlackhole.decay=1024-dt/2;s_tBlackhole.step_ms=dt;
#if FLIP_MULTICORE_ENABLE
    if(g_blackhole_multicore_enabled)
        flip_parallel_sweep(blackhole_advect_rows,NULL,BLACKHOLE_FH-1,0);
    else
#endif
        blackhole_advect_rows(NULL,1,BLACKHOLE_FH-1,0);
    s_tBlackhole.bank^=1;
    for(unsigned i=0;i<BLACKHOLE_PARTICLES;i++) {
        blackhole_particle_t *p=&s_tBlackhole.particles[i];
        p->radius-=p->drift*2*dt/128;
        if(p->radius<13*256) {
            p->radius=(48+(int)(blackhole_random()%5))*256;
            p->phase=(uint16_t)blackhole_random();
        }
        int radius=p->radius>>8;
        int rate=22+(2800-radius*radius)/24;
        p->phase=(uint16_t)(p->phase+((rate*dt*215)>>11));
        int px=81*256+(p->radius*blackhole_sin((uint16_t)(p->phase+16384))>>14);
        int py=61*256+(p->radius*blackhole_sin(p->phase)>>14);
        unsigned strength=(unsigned)p->brightness*45u*(unsigned)dt/32;
        blackhole_splat(px,py,strength>65535u?65535u:strength);
    }
    blackhole_update_rays(elapsed,pressed && held_ms>=BLACKHOLE_RAY_HOLD_MS);
}

typedef struct blackhole_draw_job_t {
    int16_t x,y,width;
    uint8_t *buffer;
    uint32_t stride;
} blackhole_draw_job_t;

/* Radial mip levels keep tiny fragments stable when the disk is edge-on. */
static unsigned blackhole_fragment_level(unsigned radial,uint16_t phase,unsigned level)
{
    static const uint8_t *const levels[]={s_chBlackholeFragments0,s_chBlackholeFragments1,
                                        s_chBlackholeFragments2,s_chBlackholeFragments3};
    const uint8_t *map=levels[level];
    int r=(int)((radial*4u)>>level)-128;
    r=blackhole_clamp(r,0,((256>>level)-2)*256+255);
    unsigned row=(unsigned)r>>8,fy=(unsigned)r&255u;
    unsigned column=phase>>8,next=(column+1u)&255u,fx=phase&255u;
    unsigned a=(map[row*256+column]*(256u-fx)+map[row*256+next]*fx)>>8;
    unsigned b=(map[(row+1)*256+column]*(256u-fx)+map[(row+1)*256+next]*fx)>>8;
    return (a*(256u-fy)+b*fy)>>8;
}
static unsigned blackhole_fragments(unsigned radial,uint16_t phase,int footprint)
{
    unsigned level=footprint<128?0:footprint<256?1:2;
    unsigned mix=(unsigned)blackhole_clamp((footprint-(64<<level))*(4>>level),0,256);
    unsigned a=blackhole_fragment_level(radial,phase,level);
    unsigned b=blackhole_fragment_level(radial,phase,level+1);
    return (a*(256u-mix)+b*mix)>>8;
}
/* Bilinear scalar reconstruction in the disk plane; palette is applied last. */
static unsigned BLACKHOLE_HOT(blackhole_disk)(int dx,int dy)
{
    if(blackhole_abs(dx)>=54*256 || blackhole_abs(dy)>=54*256)return 0;
    int r2=(dx*dx+dy*dy)>>16;
    if(r2>=54*54)return 0;
    unsigned profile=(s_tBlackhole.profile[r2>>4]*(unsigned)(16-(r2&15))
                     +s_tBlackhole.profile[(r2>>4)+1]*(unsigned)(r2&15))>>4;
    if(!profile)return 0;
    unsigned scale=(s_hwBlackholeRadialMap[r2>>4]*(unsigned)(16-(r2&15))
                   +s_hwBlackholeRadialMap[(r2>>4)+1]*(unsigned)(r2&15))>>4;
    unsigned radius=(s_hwBlackholeRadius[r2>>4]*(unsigned)(16-(r2&15))
                    +s_hwBlackholeRadius[(r2>>4)+1]*(unsigned)(r2&15))>>4;
    unsigned inv_radius=(s_hwBlackholeInvRadius[r2>>4]*(unsigned)(16-(r2&15))
                        +s_hwBlackholeInvRadius[(r2>>4)+1]*(unsigned)(r2&15))>>4;
    /* Widen the reconstruction filter as radial ribbons become subpixel
     * on the foreshortened disk. The lookup levels conserve their energy. */
    unsigned vertical=(unsigned)blackhole_abs(dy)*inv_radius>>14;
    int footprint=102+((s_tBlackhole.inverse_y-102)*(int)vertical>>8);
    unsigned derivative=(s_hwBlackholeRadialDerivative[r2>>4]*(unsigned)(16-(r2&15))
                         +s_hwBlackholeRadialDerivative[(r2>>4)+1]*(unsigned)(r2&15))>>4;
    footprint=footprint*(int)derivative>>12;
    /* Use the smaller unit-circle component: its asin table stays well
     * conditioned at every octant. No per-pixel division or float math. */
    int ax=blackhole_abs(dx),ay=blackhole_abs(dy);
    unsigned unit=(unsigned)blackhole_clamp((int)((unsigned)(ax<ay?ax:ay)*inv_radius>>6),0,182*256-1);
    int angle=s_hwBlackholeAsin[unit>>8]
        +((s_hwBlackholeAsin[(unit>>8)+1]-s_hwBlackholeAsin[unit>>8])*(int)(unit&255u)>>8);
    if(ay>ax)angle=16384-angle;
    if(dx<0)angle=32768-angle;
    if(dy<0)angle=-angle;
    dx=(dx*(int)scale)>>12;dy=(dy*(int)scale)>>12;
    int ix=dx>>8,iy=dy>>8;
    int c=(iy+61)*BLACKHOLE_FW+ix+81;
    unsigned fx=(unsigned)dx&255u,fy=(unsigned)dy&255u;
    const uint16_t *field=s_tBlackhole.field[s_tBlackhole.bank];
    unsigned a=(field[c]*(256u-fx)+field[c+1]*fx)>>8;
    unsigned b=(field[c+BLACKHOLE_FW]*(256u-fx)+field[c+BLACKHOLE_FW+1]*fx)>>8;
    unsigned texture=(a*(256u-fy)+b*fy)>>8;
    /* The advected field heats and gently displaces the orbiting ribbons. */
    int bend=((int)texture-12000)>>9;
    int radial=blackhole_clamp((int)(radius*scale>>12)+bend,0,64*256-1);
    int drift=((radial-32*256)*s_tBlackhole.shear)>>8;
    unsigned fragment=blackhole_fragments((unsigned)radial,(uint16_t)(angle+drift-s_tBlackhole.phase),footprint);
    unsigned heat=(unsigned)blackhole_clamp(2450-r2,0,2450);
    unsigned gain=110u+(heat*heat>>13);
    unsigned light=780u+texture/16u+((16900u+texture)*fragment>>8);
    return ((light*gain>>8)*profile)>>10;
}

/* The shadow and every optical layer use the same screen-space radius.
 * Disk coordinates only affect illumination and the flow of the filaments. */
static unsigned BLACKHOLE_HOT(blackhole_lens)(int rr,int rx,int ry)
{
    const blackhole_optics_t *p=&s_tBlackholeOptics[rr-BLACKHOLE_SHADOW_RR-1];
    int side=(rx*p->inv)>>15;   /* projected screen x / radius, Q8 */
    unsigned gain=(unsigned)(246-((side*58)>>8));
    unsigned light=p->rim;
    if(p->energy) {
        int drift=((p->radius-32*256)*s_tBlackhole.shear)>>8;
        uint16_t phase=(uint16_t)(49152+side*52+drift-s_tBlackhole.phase);
        unsigned flow=blackhole_fragment_level(p->radius,phase,2);
        unsigned arc=((94u+flow*2u)*p->energy)>>8;
        if(ry>=0)arc=arc*7u/8u;
        light+=arc;
    }
    return (light*gain)>>8;
}
static uint16_t BLACKHOLE_HOT(blackhole_pixel)(int x,int y)
{
    if(x<BLACKHOLE_LEFT || x>=BLACKHOLE_RIGHT)return 0;
    int dx=x-(s_tBlackhole.cx>>8),dy=y-(s_tBlackhole.cy>>8);
    int rr=dx*dx+dy*dy;
    int rx=(dx*s_tBlackhole.view_cos+dy*s_tBlackhole.view_sin)>>6;
    int ry=(dy*s_tBlackhole.view_cos-dx*s_tBlackhole.view_sin)>>6;
    if(rr<=BLACKHOLE_SHADOW_RR && ry<=0)return 0;
    unsigned disk=blackhole_disk((rx*102)>>8,(ry*s_tBlackhole.inverse_y)>>8);
    /* Approaching gas is brighter. A shoulder rolls highlights off into
     * ivory so detail remains visible after conversion to RGB565. */
    int beam=blackhole_clamp(241-((rx*5)>>9),132,345);
    /* Let the outer disk fade before the prism edge, even at full tilt. */
    if(disk) {
        if(ry<=0 && rr<2064)beam=beam*blackhole_clamp(rr-1040,0,1024)>>10;
        int fade=blackhole_clamp(120-blackhole_abs(x-160),0,22);
        if(fade<22)beam=(beam*fade*fade*135)>>16;
    }
    unsigned exposure=(disk*(unsigned)beam)>>16;
    unsigned light=s_chBlackholeResponse[exposure>511?511:exposure];
    if(rr>BLACKHOLE_SHADOW_RR && rr<=BLACKHOLE_LENS_RADIUS*BLACKHOLE_LENS_RADIUS) {
        unsigned lens=blackhole_lens(rr,rx,ry);
        unsigned front=ry>0?light:lens;
        unsigned back=ry>0?lens:light;
        unsigned opacity=(unsigned)blackhole_clamp((int)(front*3u>>1),0,245);
        light=front+((back*(256u-opacity))>>8);
    }
    return s_tBlackhole.palette[light>255?255:light];
}


/* Conservative scanline bounds for the projected disk and its lens/rim.
 * Q14 rotation has positive cosine throughout the supported tilt range.
 * Two-pixel guards cover fixed-point truncation at either boundary. */
static bool blackhole_row_span(int y,int *left,int *right)
{
    int dy=y-(s_tBlackhole.cy>>8),c=s_tBlackhole.view_cos,s=s_tBlackhole.view_sin;
    if(c<=0 || s_tBlackhole.inverse_y<=0) {*left=0;*right=319;return true;}
    int half_y=(54*256+s_tBlackhole.inverse_y-1)/s_tBlackhole.inverse_y+2;
    int lo=(-138*16384-dy*s)/c-2,hi=(138*16384-dy*s)/c+2;
    if(s) {
        int a=(dy*c-half_y*16384)/s,b=(dy*c+half_y*16384)/s;
        if(a>b) {int swap=a;a=b;b=swap;}
        if(lo<a-2)lo=a-2;
        if(hi>b+2)hi=b+2;
    } else if(blackhole_abs(dy)>half_y) {
        lo=1;hi=0;
    }
    /* Include the photon ring and its soft falloff. */
    if(blackhole_abs(dy)<=BLACKHOLE_LENS_RADIUS) {
        const int r=s_chBlackholeSpan[blackhole_abs(dy)];
        if(lo>hi) {lo=-r;hi=r;}
        else {if(lo>-r)lo=-r;if(hi<r)hi=r;}
    }
    int cx=s_tBlackhole.cx>>8;
    *left=blackhole_clamp(lo+cx,BLACKHOLE_LEFT,BLACKHOLE_RIGHT);
    *right=blackhole_clamp(hi+cx,BLACKHOLE_LEFT-1,BLACKHOLE_RIGHT-1);
    return *left<=*right;
}
/* Subpixel additive strokes. Each worker writes only its own ROI rows;
 * the centre test keeps every incoming strand outside the black shadow. */
static void blackhole_ray_plot(const blackhole_draw_job_t *job,int top,int bottom,
                               int xq4,int yq4,uint16_t colour)
{
    int x=xq4>>4,y=yq4>>4;
    unsigned fx=(unsigned)xq4&15u,fy=(unsigned)yq4&15u;
    for(int oy=0;oy<2;oy++)for(int ox=0;ox<2;ox++) {
        int px=x+ox,py=y+oy;
        if(px<BLACKHOLE_LEFT || px>=BLACKHOLE_RIGHT)continue;
        if(px<job->x || px>=job->x+job->width || py<top || py>=bottom)continue;
        int dx=px-(s_tBlackhole.cx>>8),dy=py-(s_tBlackhole.cy>>8);
        if(dx*dx+dy*dy<=BLACKHOLE_SHADOW_RR)continue;
        unsigned weight=(ox?fx:16u-fx)*(oy?fy:16u-fy);
        if(!weight)continue;
        uint8_t *target=job->buffer+(py-job->y)*job->stride+(px-job->x)*2;
        uint16_t old;
        memcpy(&old,target,2);
        unsigned r=(old>>11)+((colour>>11)*weight>>8);
        unsigned g=((old>>5)&63u)+(((colour>>5)&63u)*weight>>8);
        unsigned b=(old&31u)+((colour&31u)*weight>>8);
        uint16_t result=(uint16_t)(((r>31?31:r)<<11)|((g>63?63:g)<<5)|(b>31?31:b));
        memcpy(target,&result,2);
    }
}
static void BLACKHOLE_HOT(blackhole_draw_rays)(const blackhole_draw_job_t *job,
                                               int16_t first,int16_t end)
{
    int top=job->y+first-1,bottom=job->y+end-1;
    for(unsigned i=0;i<BLACKHOLE_RAYS;i++) {
        if(!s_tBlackhole.rays[i].age)continue;
        for(unsigned j=0;j<BLACKHOLE_RAY_POINTS-1;j++) {
            const blackhole_ray_point_t *a=&s_tBlackhole.ray_points[i][j];
            const blackhole_ray_point_t *b=a+1;
            if(!a->colour || !b->colour)continue;
            int left=(job->x-2)*16,right=(job->x+job->width+1)*16;
            if((a->x<left && b->x<left) || (a->x>=right && b->x>=right)
               ||(a->y<(top-2)*16 && b->y<(top-2)*16)
               ||(a->y>=(bottom+1)*16 && b->y>=(bottom+1)*16))continue;
            int dx=b->x-a->x,dy=b->y-a->y;
            int length=blackhole_abs(dx)>blackhole_abs(dy)?blackhole_abs(dx):blackhole_abs(dy);
            int steps=(length+15)>>4;
            if(steps<1)steps=1;
            int x=a->x*256,y=a->y*256,step_x=dx*256/steps,step_y=dy*256/steps;
            /* A short, warm penumbra tapers along the leading 240 ms.
             * Use the dominant axis to cover both sides of the stroke. */
            bool sideways=blackhole_abs(dx)<blackhole_abs(dy);
            int ox=sideways?16:0,oy=sideways?0:16;
            unsigned glow=j<12?(12u-j)*(a->colour>>11):0;
            uint16_t warm=(uint16_t)(((glow>>5)<<11)|((glow>>6)<<5));
            for(int k=0;k<steps;k++,x+=step_x,y+=step_y) {
                int px=x>>8,py=y>>8;
                blackhole_ray_plot(job,top,bottom,px,py,a->colour);
                if(warm) {
                    blackhole_ray_plot(job,top,bottom,px+ox,py+oy,warm);
                    blackhole_ray_plot(job,top,bottom,px-ox,py-oy,warm);
                }
            }
        }
    }
}
static void BLACKHOLE_HOT(blackhole_draw_rows)(void *context,int16_t first,
                                          int16_t end,uint8_t colour)
{
    (void)colour;
    const blackhole_draw_job_t *job=context;
    uint8_t *row=job->buffer+(uint32_t)(first-1)*job->stride;
    if(!g_blackhole_raster_culling_enabled) {
        for(int y=job->y+first-1;y<job->y+end-1;y++) {
            for(int x=0;x<job->width;x++) {
                uint16_t rgb=blackhole_pixel(job->x+x,y);
                memcpy(row+x*2,&rgb,2);
            }
            row+=job->stride;
        }
        blackhole_draw_rays(job,first,end);
        return;
    }
    for(int y=job->y+first-1;y<job->y+end-1;y++) {
        memset(row,0,(size_t)job->width*2);
        int left,right;
        if(blackhole_row_span(y,&left,&right)) {
            if(left<job->x)left=job->x;
            if(right>=job->x+job->width)right=job->x+job->width-1;
            for(int x=left;x<=right;x++) {
                uint16_t rgb=blackhole_pixel(x,y);
                memcpy(row+(x-job->x)*2,&rgb,2);
            }
        }
        row+=job->stride;
    }
    blackhole_draw_rays(job,first,end);
}
/* Clip the small power prompt to each PFB tile. The previous row sweep has
 * joined both cores, so rays cannot overdraw the countdown. */
static void prompt_rect(const blackhole_draw_job_t *job, int height,
                        int x, int y, int w, int h, uint16_t colour)
{
    int right=x+w, bottom=y+h;
    if (x<job->x) x=job->x;
    if (y<job->y) y=job->y;
    if (right>job->x+job->width) right=job->x+job->width;
    if (bottom>job->y+height) bottom=job->y+height;
    if (right<=x || bottom<=y) return;
    for (int py=y; py<bottom; ++py) {
        uint8_t *pixel=job->buffer+(py-job->y)*job->stride+(x-job->x)*2;
        for (int px=x; px<right; ++px, pixel+=2) {
            memcpy(pixel,&colour,2);
        }
    }
}

static void blackhole_power_prompt(const blackhole_draw_job_t *job,int height,uint16_t ms)
{
    enum { GAP, P, W, R, O, F, E, L, A, S, ONE, TWO, THREE };
    static const uint8_t glyph[][7]={
        {0}, {30,17,17,30,16,16,16}, {17,17,17,21,21,21,10},
        {30,17,17,30,20,18,17}, {14,17,17,17,17,17,14},
        {31,16,16,30,16,16,16}, {31,16,16,30,16,16,31},
        {16,16,16,16,16,16,31}, {14,17,17,31,17,17,17},
        {15,16,16,14,1,1,30}, {4,12,4,4,4,4,14},
        {14,17,1,2,4,8,31}, {30,1,1,14,1,1,30}
    };
    static const uint8_t release[]={R,E,L,E,A,S,E};
    static const uint8_t countdown[]={P,W,R,GAP,O,F,F,GAP,THREE};
    enum { LEFT=92, TOP=22, WIDTH=136, HEIGHT=38, BAR_WIDTH=106 };
    if (ms<POWER_KEY_OFF_HINT_MS || job->y>=TOP+HEIGHT || job->y+height<=TOP ||
        job->x>=LEFT+WIDTH || job->x+job->width<=LEFT) return;

    const bool done=ms>=POWER_KEY_OFF_HOLD_MS;
    const uint16_t amber=0xfe05, dark=0x1082, track=0x49c3;
    const uint8_t *message=done ? release : countdown;
    const int count=done ? 7 : 9;
    const int left=BLACKHOLE_W/2-(count*12-2)/2;
    const int top=TOP+(done ? 12 : 8);
    prompt_rect(job,height,LEFT+3,TOP,WIDTH-6,HEIGHT,dark);
    prompt_rect(job,height,LEFT,TOP+3,WIDTH,HEIGHT-6,dark);
    if (!done) {
        const unsigned remaining=POWER_KEY_OFF_HOLD_MS-ms;
        const unsigned duration=POWER_KEY_OFF_HOLD_MS-POWER_KEY_OFF_HINT_MS;
        const int fill=(int)((remaining*BAR_WIDTH+duration-1)/duration);
        prompt_rect(job,height,left,TOP+27,BAR_WIDTH,3,track);
        prompt_rect(job,height,left,TOP+27,fill,3,amber);
    }
    for (int i=0;i<count;++i) {
        unsigned symbol=message[i];
        if (symbol==THREE) symbol-=(ms-POWER_KEY_OFF_HINT_MS)/1000u;
        for (int y=0;y<7;++y) {
            const int py=top+2*y;
            if (py+2<=job->y || py>=job->y+height) continue;
            for (int x=0;x<5;++x) {
                if (glyph[symbol][y] & (16u>>x))
                    prompt_rect(job,height,left+12*i+2*x,py,2,2,amber);
            }
        }
    }
}

static bool blackhole_render_roi(int16_t x,int16_t y,int16_t width,int16_t height,
                               uint8_t *buffer,uint32_t stride)
{
    if(!buffer || x<0 || y<0 || width<=0 || height<=0 || x+width>320 || y+height>240
       || stride<(uint32_t)width*2u)return false;
    blackhole_draw_job_t job={x,y,width,buffer,stride};
#if FLIP_MULTICORE_ENABLE
    if(g_blackhole_multicore_enabled && width>=64 && height>=8)
        flip_parallel_sweep(blackhole_draw_rows,&job,height+1,0);
    else
#endif
        blackhole_draw_rows(&job,1,height+1,0);
    if (s_tBlackhole.shutdown_ms)
        blackhole_power_prompt(&job,height,s_tBlackhole.shutdown_ms);
    return true;
}

/*============================ ARM-2D SCENE ==================================*/
#ifndef BLACKHOLE_HOST_TEST
#if defined(RTE_Acceleration_Arm_2D_Helper_PFB)
#undef this
#define this (*ptThis)
static arm_2d_err_t __blackhole_decoder_init(arm_generic_loader_t *ptObj)
{
    ARM_2D_UNUSED(ptObj);return ARM_2D_ERR_NONE;
}
static arm_2d_err_t __blackhole_decode(arm_generic_loader_t *ptObj,
    arm_2d_region_t *ptROI,uint8_t *pchBuffer,uint32_t wStride,uint_fast8_t chBitsPerPixel)
{
    ARM_2D_UNUSED(ptObj);
    if(chBitsPerPixel!=16)return ARM_2D_ERR_INVALID_PARAM;
    return blackhole_render_roi(ptROI->tLocation.iX,ptROI->tLocation.iY,
        ptROI->tSize.iWidth,ptROI->tSize.iHeight,pchBuffer,wStride)
        ? ARM_2D_ERR_NONE : ARM_2D_ERR_INVALID_PARAM;
}
static void __on_scene_blackhole_load(arm_2d_scene_t *ptScene)
{
    user_scene_blackhole_t *ptThis=(user_scene_blackhole_t *)ptScene;
    arm_generic_loader_on_load(&this.tBlackhole.use_as__arm_generic_loader_t);
}
static void __on_scene_blackhole_frame_start(arm_2d_scene_t *ptScene)
{
    user_scene_blackhole_t *ptThis=(user_scene_blackhole_t *)ptScene;
    arm_generic_loader_on_frame_start(&this.tBlackhole.use_as__arm_generic_loader_t);
    qmi8658_fire_motion_t motion={0};
    (void)qmi8658_motion_get_fire_motion(&motion);
    power_key_snapshot_t key=power_key_get_snapshot();
    s_tBlackhole.shutdown_ms=key.shutdown_ms;
    uint16_t released=0;
    if(this.wReleaseSequence!=key.release_sequence) {
        this.wReleaseSequence=key.release_sequence;released=key.last_hold_ms;
    }
    uint32_t now=get_system_ms();
    blackhole_update(now,motion.gravity_x_q15,motion.gravity_y_q15,
                   key.pressed,key.hold_ms,released);
}
static void __on_scene_blackhole_frame_complete(arm_2d_scene_t *ptScene)
{
    user_scene_blackhole_t *ptThis=(user_scene_blackhole_t *)ptScene;
    arm_generic_loader_on_frame_complete(&this.tBlackhole.use_as__arm_generic_loader_t);
}
static void __on_scene_blackhole_depose(arm_2d_scene_t *ptScene)
{
    user_scene_blackhole_t *ptThis=(user_scene_blackhole_t *)ptScene;
    arm_generic_loader_depose(&this.tBlackhole.use_as__arm_generic_loader_t);
    ptScene->ptPlayer=NULL;
    if(!this.bUserAllocated)__arm_2d_free_scratch_memory(ARM_2D_MEM_TYPE_UNSPECIFIED,ptThis);
}
static IMPL_PFB_ON_DRAW(__pfb_draw_scene_blackhole_handler)
{
    user_scene_blackhole_t *ptThis=(user_scene_blackhole_t *)pTarget;
    ARM_2D_UNUSED(bIsNewFrame);
    arm_2d_canvas(ptTile,__top_canvas) {
        arm_2d_align_centre(__top_canvas,BLACKHOLE_W,BLACKHOLE_H) {
            arm_2d_tile_copy_only(&this.tBlackhole.tTile,ptTile,&__centre_region);
        }
    }
    ARM_2D_OP_WAIT_ASYNC();return arm_fsm_rt_cpl;
}
ARM_NONNULL(1)
user_scene_blackhole_t *__arm_2d_scene_blackhole_init(arm_2d_scene_player_t *ptDispAdapter,
                                                user_scene_blackhole_t *ptThis)
{
    bool bUserAllocated=ptThis!=NULL;
    if(!ptThis) {
        ptThis=__arm_2d_allocate_scratch_memory(sizeof(*ptThis),
            __alignof__(user_scene_blackhole_t),ARM_2D_MEM_TYPE_UNSPECIFIED);
        if(!ptThis)return NULL;
    }
    *ptThis=(user_scene_blackhole_t){
        .use_as__arm_2d_scene_t={
            .tCanvas={GLCD_COLOR_BLACK},.fnScene=&__pfb_draw_scene_blackhole_handler,
            .fnOnLoad=&__on_scene_blackhole_load,.fnOnFrameStart=&__on_scene_blackhole_frame_start,
            .fnOnFrameCPL=&__on_scene_blackhole_frame_complete,.fnDepose=&__on_scene_blackhole_depose,
            .bUseDirtyRegionHelper=false,
        },.bUserAllocated=bUserAllocated,
        .wReleaseSequence=power_key_get_snapshot().release_sequence,
    };
    arm_generic_loader_cfg_t cfg={
        .tColourInfo.chScheme=ARM_2D_COLOUR_RGB565,.bBlendWithBG=false,
        .UserDecoder={.fnDecoderInit=&__blackhole_decoder_init,.fnDecode=&__blackhole_decode},
        .ptScene=&this.use_as__arm_2d_scene_t,
    };
    blackhole_init(get_system_ms());
    if(arm_generic_loader_init(&this.tBlackhole.use_as__arm_generic_loader_t,&cfg)<0) {
        arm_generic_loader_depose(&this.tBlackhole.use_as__arm_generic_loader_t);
        if(!bUserAllocated)__arm_2d_free_scratch_memory(ARM_2D_MEM_TYPE_UNSPECIFIED,ptThis);
        return NULL;
    }
    this.tBlackhole.tTile.tRegion.tSize=(arm_2d_size_t){BLACKHOLE_W,BLACKHOLE_H};
    arm_2d_scene_player_append_scenes(ptDispAdapter,&this.use_as__arm_2d_scene_t,1);
    return ptThis;
}
#endif
#endif
