/* SPDX-License-Identifier: Apache-2.0
 * Overlay commands are prepared once per frame, then clipped to each PFB.
 * World effects and telemetry share the same view as the aircraft mesh. */
#include "hud.h"
#include "opposition.h"
#include "../application/power_key.h"
#include <string.h>

enum { INK=0x10e4, MINT=0xb716, WHITE=0xef7c, RED=0xf269, AMBER=0xfecd,
       PALE=0xe79b, GREEN=0x87b3, MAX_STREAKS=48, MAX_LIGHTS=86 };
typedef struct { pixel_t a,b; int16_t alpha; uint16_t colour; } streak_t;
typedef struct { pixel_t p; int dx,dy,inv,z; } exhaust_t;
typedef struct { pixel_t p; int radius,colour,alpha; } flash_t;
static struct {
    pixel_t aim,target[FOES],radar[FOES],missile,incoming;
    const uint16_t *rear;
    int rad[FOES],range[FOES];
    bool seen[FOES],visible;
    streak_t lines[MAX_STREAKS];
    exhaust_t jet[2];
    int count,lights,foreground;
    uint16_t power_hold_ms;
    flash_t glow[MAX_LIGHTS];
} hud;

static inline int low(int a,int b) { return a<b?a:b; }
static inline int high(int a,int b) { return a>b?a:b; }

/* Lens reflections lie on the line from the sun through the optical centre.
 * Their screen-space positions depend on the chase camera, not the airframe.
 * Prepare once, then both cores read the same small RGB565 addition tables. */
enum { GOLD, AQUA, COPPER, TINTS };
typedef struct {
    int8_t axis;                     /* Q6, +64 at the sun, -64 opposite */
    uint8_t radius, tint, power;
    bool ring;
} reflection_t;
static const reflection_t optics[]={
    { 64, 26, GOLD,   23, false },
    { 38,  5, AQUA,   15, false },
    { 22,  3, GOLD,   19, false },
    {-24, 10, COPPER, 12, false },
    {-36,  4, AQUA,   24, false },
    {-60,  7, GOLD,   10, false },
    {-81, 19, AQUA,   12, true  },
};
enum { REFLECTIONS=sizeof optics/sizeof *optics };
static struct {
    bool visible,initialized;
    pixel_t pos[REFLECTIONS];
    int falloff[REFLECTIONS];
    uint8_t profile[REFLECTIONS][64];
    uint32_t add[TINTS][33];
} lens;

static void lens_init(void)
{
    /* Squared-distance profiles are constant for the entire flight. */
    for (int i=0;i<REFLECTIONS;i++) {
        const reflection_t *a=optics+i;
        lens.falloff[i]=(64<<12)/(a->radius*a->radius);
        for (int t=0;t<64;t++) {
            int f=a->ring ? high(0,64-abs(t-45)*4) : 64-t;
            lens.profile[i][t]=(uint8_t)((a->power*f*f+2048)>>12);
        }
    }
    lens.initialized=true;
}

static void lens_prepare(lens_source_t s)
{
    lens.visible=s.gain>=4;
    if (!lens.visible) return;
    if (!lens.initialized) lens_init();
    for (int i=0;i<REFLECTIONS;i++) {
        const reflection_t *a=optics+i;
        lens.pos[i]=(pixel_t){CX+((s.dx*a->axis)>>7),CY+((s.dy*a->axis)>>7)};
    }
    /* Open lanes between B, R and G for independent saturating addition. */
    static const uint8_t tint[TINTS][3]={{14,23,8},{4,17,11},{12,12,3}};
    for (int k=0;k<TINTS;k++) for (int i=0;i<=32;i++) {
        int a=i*s.gain;
        unsigned red=(tint[k][0]*a+4096)>>13;
        unsigned green=(tint[k][1]*a+4096)>>13;
        unsigned blue=(tint[k][2]*a+4096)>>13;
        lens.add[k][i]=(green<<21)|(red<<11)|blue;
    }
}

static inline void expose(uint16_t *dst,uint32_t light)
{
    uint32_t p=*dst;
    uint32_t sum=(((p<<16)|p)&0x07e0f81fu)+light;
    uint32_t c=sum&0x08010020u;
    uint32_t saturated=c-((c&0x08000000u)>>6)-((c&0x10020u)>>5);
    sum=(sum|saturated)&0x07e0f81fu;
    *dst=(uint16_t)(sum|(sum>>16));
}

static void lens_reflections(const thd_tile_t *r)
{
    for (int i=0;i<REFLECTIONS;i++) {
        pixel_t p=lens.pos[i];
        const reflection_t *a=optics+i;
        int rad=a->radius;
        int lo=high(r->y,p.y-rad),hi=low(r->y+r->h,p.y+rad+1);
        if (lo>=hi) continue;
        int left=high(r->x,p.x-rad),right=low(r->x+r->w,p.x+rad+1);
        if (left>=right) continue;
        const uint32_t *rgb=lens.add[a->tint];
        const uint8_t *profile=lens.profile[i];
        int inv=lens.falloff[i];
        for (int y=lo;y<hi;y++) {
            uint16_t *dst=r->rgb+(y-r->y)*r->stride;
            int dy=y-p.y;
            for (int x=left;x<right;x++) {
                int dx=x-p.x,t=((dx*dx+dy*dy)*inv)>>12;
                if (t>=64) continue;
                uint32_t light=rgb[profile[t]];
                if (light) expose(dst+(x-r->x),light);
            }
        }
    }
}

/* Keep the short diffraction pass out of the SRAM-resident pixel loop. */
__attribute__((noinline)) static void lens_rays(const thd_tile_t *r)
{
    pixel_t p=lens.pos[0];
    if (p.x+60<r->x || p.x-60>=r->x+r->w) return;
    int lo=high(r->y,p.y-27),hi=low(r->y+r->h,p.y+28);
    for (int y=lo;y<hi;y++) {
        int dy=abs(y-p.y);
        uint16_t *dst=r->rgb+(y-r->y)*r->stride;
        if (dy<=1) {
            int left=high(r->x,p.x-60),right=low(r->x+r->w,p.x+61);
            for (int x=left;x<right;x++) {
                int f=60-abs(x-p.x);
                int a=(f*f)>>(dy?9:7);
                expose(dst+(x-r->x),lens.add[GOLD][a]);
            }
        }
        if (dy<=3) continue;
        int offset=dy*37,frac=offset&63;
        int a=27-dy;
        for (int side=-1;side<=1;side+=2) {
            int x=p.x+side*(offset>>6)-r->x;
            if ((unsigned)x<(unsigned)r->w)
                expose(dst+x,lens.add[GOLD][(a*(64-frac))>>6]);
            x+=side;
            if ((unsigned)x<(unsigned)r->w)
                expose(dst+x,lens.add[GOLD][(a*frac)>>6]);
        }
    }
}

static inline uint16_t mix(uint32_t a,uint32_t b,int alpha)
{
    const uint32_t mask=0x07e0f81fu;
    a=(a|a<<16)&mask;
    b=(b|b<<16)&mask;
    uint32_t c=((a*(32-alpha)+b*alpha)>>5)&mask;
    return (uint16_t)(c|c>>16);
}
static inline void dot2(const thd_tile_t *r,int x,int y,int c,int alpha)
{
    x-=r->x; y-=r->y;
    if ((unsigned)x>=(unsigned)r->w || (unsigned)y>=(unsigned)r->h) return;
    uint16_t *out=r->rgb+y*r->stride+x;
    *out=alpha==32?(uint16_t)c:mix(*out,c,alpha);
}

static void line3(vec_t a,vec_t b,int opacity,int colour)
{
    if (hud.count>=MAX_STREAKS || a.z<5*M || b.z<5*M) return;
    pixel_t p=screen(a),q=screen(b);
    if (abs(p.x-CX)>360 || abs(p.y-CY)>360 ||
        abs(q.x-CX)>420 || abs(q.y-CY)>420) return;
    hud.lines[hud.count++]=(streak_t){p,q,opacity,colour};
}

static void streak(vec_t a,vec_t b,int opacity)
{
    line3(a,b,opacity,WHITE);
}

static void light(pixel_t p,int r,int c,int alpha)
{
    if (hud.lights<MAX_LIGHTS && r>0 && alpha>0)
        hud.glow[hud.lights++]=(flash_t){p,r,c,alpha};
}

/* Prepare the expanding impact cloud in the target's moving reference frame. */
static void impact(void)
{
    vec_t v=view(sim.burst);
    if (!sim.smoke || v.z<12*M || abs(v.x)>v.z || abs(v.y)>v.z) return;
    pixel_t p=screen(v);
    int age=BURST_TICKS-sim.smoke;
    int extent=clamp(FOCAL*14*M/v.z,8,30);
    int span=extent*age/(age+8);
    int fade=clamp(sim.smoke*2,0,28);
    for (int i=0;i<10;i++) {
        int t=i*6207,offset=span*(3+i%5)/7;
        pixel_t a={p.x+mul(cosine(t),offset),p.y+mul(sine(t),offset)-age/4};
        light(a,2+span*(4+i%3)/7,i%2?0x2946:0x49e7,fade);
    }
    for (int i=0;i<10;i++) {
        int t=i*6207+age*19,offset=span*(3+i%5)/8;
        pixel_t a={p.x+mul(cosine(t),offset),p.y+mul(sine(t),offset)-age/6};
        int hot=clamp(23-age+(i*7)%9,0,21);
        light(a,(4+extent)*hot/30,i%2?0xb266:0xe443,clamp(hot*3,0,32));
        light(a,(2+extent)*hot/62,i%2?0xff0b:0xff96,clamp(hot*2,0,32));
    }
    light(p,extent*2,0xff26,clamp(31-age*2,0,30));
    light(p,extent,WHITE,clamp(48-age*5,0,32));
}

static pixel_t bearing(basis_t level,vec_t pos)
{
    vec_t l=local(level,pos);
    int x=l.x/(M*16), y=-l.z/(M*16);
    while (x*x+y*y>17*17) { x=x*7/8; y=y*7/8; }
    return (pixel_t){x,y};
}

static void countermeasures(void)
{
    if (!sim.decoy.life) return;
    int age=FLARE_TICKS-sim.decoy.life;
    int intensity=clamp(sim.decoy.life*3,0,32);
    for (int k=0;k<FLARE_POINTS;k++) {
        vec_t hot=view(flare_position(k,age));
        if (hot.z>5*M && abs(hot.x)<hot.z && abs(hot.y)<hot.z) {
            pixel_t p=screen(hot);
            light(p,5+((age+k)&1),0xf4c5,intensity*2/3);
            light(p,3,0xff4a,intensity);
            light(p,1,0xfffc,intensity);
        }
        vec_t a=hot;
        for (int j=0;j<3 && j*9<age;j++) {
            int back=low((j+1)*9,age);
            vec_t b=view(flare_position(k,age-back));
            b=sub(b,local(sim.cam,(vec_t){sim.decoy.drift.x*back,
                    sim.decoy.drift.y*back,sim.decoy.drift.z*back}));
            line3(a,b,(26-j*8)*intensity/32,j?0xe6d7:0xff71);
            a=b;
        }
    }
}

void hud_prepare(const uint16_t *rear,lens_source_t sun,uint16_t power_hold_ms)
{
    hud.power_hold_ms=power_hold_ms;
    lens_prepare(sun);
    hud.rear=rear;
    hud.count=hud.lights=0;
    /* Align the sight with the right-side barrel at a typical gun range. */
    hud.aim=screen(view(world(sim.plane,(vec_t){94,21,160*M})));
    basis_t level=attitude(sim.heading,0,0);
    for (int i=0;i<FOES;i++) {
        const foe_t *a=&sim.enemy[i];
        vec_t p=view(a->p);
        hud.radar[i]=bearing(level,a->p);
        hud.seen[i]=false;
        if (a->wait || p.z<23*M) continue;
        pixel_t t=screen(p);
        hud.target[i]=t;
        int size=clamp(FOCAL*(is_f15(i)?7:6)*M/p.z+4,10,50);
        if (t.x<-size || t.x>239+size || t.y<-size || t.y>239+size) continue;
        hud.seen[i]=true;
        if (a->flash) {
            light(t,4+a->flash,0xfd65,20);
            light(t,3,0xfff6,30);
        }
        hud.rad[i]=size;
        hud.range[i]=(p.z-sim.offset.z)/M;
        for (int s=-1;s<=1;s+=2) {
            bool twin=is_f15(i);
            vec_t wing=add(a->p,world(a->basis,
                (vec_t){s*(twin?408:311),0,twin?-4*M:-3*M}));
            if (p.z<124*M && (twin || s==1) && dot(a->basis.f,sim.cam.f)>8000) {
                vec_t nozzle=world(a->basis,(vec_t){twin?s*58:0,twin?-11:-3,twin?-550:-437});
                vec_t glow=view(add(a->p,nozzle));
                pixel_t pt=screen(glow);
                int rad=clamp(FOCAL*M/glow.z,1,4);
                light(pt,rad+2,0xf428,13);
                light(pt,rad,0xff4d,28);
            }
            vec_t mid=sub(wing,scale(a->basis.f,19*M));
            vec_t end=sub(wing,scale(a->basis.f,44*M));
            end.y+=2*M;
            streak(view(wing),view(mid),19);
            streak(view(mid),view(end),9);
        }
    }
    for (int i=0;i<2;i++) {
        int s=i?1:-1;
        vec_t base={s*76,-11,-541};
        vec_t a=view(world(sim.plane,base));
        int flick=mul(sine((int)(sim.tick&16383)*2441+i*5267),13);
        int power=sim.heat+abs(sim.stick_x)/4+abs(sim.stick_y)/4;
        base.z-=213+power*7/16+flick;
        vec_t b=view(world(sim.plane,base));
        pixel_t p=screen(a),q=screen(b);
        int dx=q.x-p.x,dy=q.y-p.y;
        hud.jet[i]=(exhaust_t){p,dx,dy,(1<<16)/(1+dx*dx+dy*dy),
            FOCAL*4*65536/a.z};
        if (abs(sim.bank)>460 || abs(sim.stick_y)>100) {
            vec_t tip={s*457,0,-302};
            vec_t start=view(world(sim.plane,tip));
            tip.z-=4*M;
            tip.y-=sim.stick_y/6;
            vec_t mid=view(world(sim.plane,tip));
            tip.z-=6*M;
            tip.y-=sim.stick_y/4;
            tip.x-=sim.turn_rate*3;
            int alpha=clamp(abs(sim.bank)/180+abs(sim.stick_y)/27,3,17);
            streak(start,mid,alpha);
            streak(mid,view(world(sim.plane,tip)),alpha/2);
        }
    }
    hud.visible=false;
    if (sim.inbound) hud.incoming=bearing(level,sim.hostile);
    for (int i=0;i<ROUNDS;i++) {
        round_t *b=&sim.rounds[i];
        if (!b->life || b->life==18) continue;
        vec_t end=view(b->p);
        vec_t base=view(sub(b->p,scale(b->step,12600)));
        line3(base,end,32,0xffb1);
        if (end.z>5*M && abs(end.x)<end.z && abs(end.y)<end.z)
            light(screen(end),b->life>=14?2:1,0xfff4,32);
    }
    if (sim.muzzle) {
        pixel_t p=screen(view(world(sim.plane,(vec_t){100,25,303})));
        light(p,7+sim.muzzle,0xfce5,18);
        light(p,4,0xffb1,31);
        light(p,2,WHITE,32);
    }
    if (sim.remaining) {
        vec_t p=view(sim.rocket);
        if (p.z>3*M && abs(p.x)<p.z && abs(p.y)<p.z) {
            hud.missile=screen(p);
            hud.visible=true;
            light(hud.missile,7,0xfd00,27);
            light(hud.missile,3,0xfff2,32);
        }
        for (int i=0;i<sim.trace;i++) {
            vec_t q=view(sim.trail[i]);
            streak(p,q,32-i*2);
            p=q;
        }
    }
    countermeasures();
    impact();
    hud.foreground=hud.lights;
    int age=HIT_TIME-sim.hit;
    if (age<33) {
        int side=(sim.hull&1)?-1:1;
        pixel_t p=screen(view(world(sim.plane,(vec_t){side*136,29,-338})));
        int blast=sim.hit_by_gun?14:27;
        /* An impact is in front of the skin, not occluded by the jet. */
        for (int i=0;i<7;i++) {
            int k=4717*i;
            pixel_t q={p.x+mul(cosine(k),age+4),p.y+mul(sine(k),age/2+4)+age*2};
            light(q,7+age/3,i%2?0x2925:0x41c6,clamp(36-age,0,24));
            if (age<14) light(q,12-age/2,i%2?0xf461:0xff4b,31-age*2);
        }
        light(p,blast+12,0xfc81,clamp(32-age*2,0,28));
        light(p,blast,0xff69,clamp(36-age*3,0,32));
        light(p,blast/2,0xfffa,clamp(46-age*4,0,32));
        for (int k=0;k<13 && hud.count<MAX_STREAKS;k++) {
            int t=k*6311;
            int len=4+age*(2+k%4);
            pixel_t a={p.x+mul(cosine(t),len),p.y+mul(sine(t),len)+age};
            pixel_t b={a.x-mul(cosine(t),9),a.y-mul(sine(t),9)};
            hud.lines[hud.count++]=(streak_t){a,b,clamp(40-age*2,0,32),k%2?0xffb0:0xfae5};
        }
    }
    if (sim.gun_burst) {
        for (int i=0;i<3 && hud.count<MAX_STREAKS;i++) {
            int t=(GUN_BURST_TICKS-sim.gun_burst+2*i)%6;
            int side=(((int)sim.tick/3+i)&1)?-1:1;
            pixel_t a={CX+side*(98-t*15),231-t*12};
            pixel_t b={a.x-side*16,a.y-13};
            hud.lines[hud.count++]=(streak_t){a,b,32,0xff8a};
            light(b,2,0xfe69,26);
        }
    }
}

/* Translucent streaks have a subpixel edge across their minor axis. */
void hud_trails(const thd_tile_t *r)
{
    for (int i=0;i<hud.count;i++) {
        streak_t l=hud.lines[i];
        if (high(l.a.y,l.b.y)+1<r->y || low(l.a.y,l.b.y)>=r->y+r->h ||
            high(l.a.x,l.b.x)+1<r->x || low(l.a.x,l.b.x)>=r->x+r->w) continue;
        int dx=l.b.x-l.a.x,dy=l.b.y-l.a.y,steps=high(abs(dx),abs(dy));
        if (!steps) continue;
        int x=l.a.x*256,y=l.a.y*256;
        int ax=dx*256/steps,ay=dy*256/steps;
        bool tall=abs(dy)>abs(dx);
        for (int j=0;j<steps;j++,x+=ax,y+=ay) {
            int a=(((tall?x:y)&255)*l.alpha)>>8;
            dot2(r,x>>8,y>>8,l.colour,l.alpha-a);
            dot2(r,(x>>8)+tall,(y>>8)+!tall,l.colour==WHITE?PALE:l.colour,a);
        }
    }
}

static void plume(const thd_tile_t *r,const exhaust_t *e)
{
    int x0=e->p.x,y0=e->p.y;
    const int heat7=sim.heat/7;
    int y1=low(r->y+r->h,y0+high(0,e->dy)+13);
    int x1=low(r->x+r->w,x0+high(0,e->dx)+13);
    int x2=high(r->x,x0+low(0,e->dx)-12);
    int y2=high(r->y,y0+low(0,e->dy)-12);
    if (y2>=y1 || x2>=x1) return;
    for (int y=y2;y<y1;y++) {
        uint16_t *dst=r->rgb+(y-r->y)*r->stride;
        for (int x=x2;x<x1;x++) {
            int dx=x-x0,dy=y-y0;
            int along=clamp(((dx*e->dx+dy*e->dy)*e->inv)>>8,0,256);
            int a=dx*8-((e->dx*along)>>5),b=dy*8-((e->dy*along)>>5);
            int d=(a*a+b*b)>>6;
            if (d>160) continue;
            int pulse=abs(((along*3-(int)(sim.tick&7)*16)&127)-64);
            int radius=34-(along*31>>8)-(pulse>>4);
            int gain=clamp(256-along+heat7,0,256);
            if (!gain || (d>=radius+13 && (160-d)*gain<8192)) continue;
            uint16_t col=dst[x-r->x];
            int halo=(160-d)*gain>>13;
            uint16_t hot=along<90?0xf529:0x9cfa;
            col=mix(col,hot,halo);
            int z=r->z[(y-r->y)*r->w+x-r->x];
            if (z<e->z+600+along*62 && d<radius+13) {
                int core=radius-d;
                /* Warm core, cooler translucent mixing layer. Ramp up opacity
                 * only as the afterburner fills, leaving the nozzle lip visible. */
                int alpha=clamp(core+11,0,32);
                alpha=alpha*clamp((288-along)+(sim.heat>>2),0,256)>>8;
                int energy=core*5+gain-(pulse>>1)+heat7;
                uint16_t flame=energy>370?0xfff4:energy>320?0xff2f:
                    energy>279?0xfe0a:energy>226?0xebc7:energy>172?0xbd13:0x8cba;
                col=mix(col,flame,alpha);
            }
            dst[x-r->x]=col;
        }
    }
}

void hud_effects(const thd_tile_t *r)
{
    plume(r,hud.jet);
    plume(r,hud.jet+1);
    for (int i=0;i<hud.lights;i++) {
        flash_t a=hud.glow[i];
        int rad=a.radius;
        int lo=high(r->y,a.p.y-rad),hi=low(r->y+r->h,a.p.y+rad+1);
        if (lo>=hi) continue;
        int inv=(a.alpha<<12)/(rad*rad);
        for (int y=lo;y<hi;y++) {
            for (int x=high(r->x,a.p.x-rad);x<=low(r->x+r->w-1,a.p.x+rad);x++) {
                int dx=x-a.p.x,dy=y-a.p.y;
                int alpha=a.alpha-(((dx*dx+dy*dy)*inv)>>12);
                if (alpha>0 && (i>=hud.foreground || r->z[(y-r->y)*r->w+x-r->x]<(rad<=9?33500:25000)))
                    dot2(r,x,y,a.colour,alpha);
            }
        }
    }
    if (sim.smoke>13) {
        vec_t v=view(sim.burst);
        if (v.z>15*M && abs(v.x)<v.z && abs(v.y)<v.z) {
            int age=BURST_TICKS-sim.smoke;
            pixel_t c=screen(v);
            for (int k=0;k<15;k++) {
                int phi=k*6207;
                for (int j=0;j<4;j++) {
                    int len=(age+3)*((k*31)%11+6)/7-j*2;
                    int x=c.x+mul(cosine(phi),len);
                    int y=c.y+mul(sine(phi),len)+age*age/55;
                    dot2(r,x,y,j?0xe405:0xff8a,clamp(39-age-j*5,0,32));
                }
            }
        }
    }
    if (hud.visible) dot2(r,hud.missile.x,hud.missile.y,WHITE,32);
    if (lens.visible) {
        lens_reflections(r);
        lens_rays(r);
    }
}
/* Fixed-width, optically aligned 3x5 cockpit legends. */
static const uint8_t digits[][5]={
    {7,5,5,5,7},{2,6,2,2,7},{7,1,7,4,7},{7,1,7,1,7},{5,5,7,1,1},
    {7,4,7,1,7},{7,4,7,5,7},{7,1,1,2,2},{7,5,7,5,7},{7,5,7,1,7},
    {2,5,7,5,5},{6,5,6,5,6},{7,4,4,4,7},{6,5,5,5,6},{7,4,6,4,7},
    {7,4,6,4,4},{7,4,5,5,7},{5,5,7,5,5},{7,2,2,2,7},{1,1,1,5,7},
    {5,5,6,5,5},{4,4,4,4,7},{5,7,7,5,5},{5,7,7,7,5},{7,5,5,5,7},
    {7,5,7,4,4},{7,5,5,7,1},{6,5,6,5,5},{7,4,7,1,7},{7,2,2,2,2},
    {5,5,5,5,7},{5,5,5,5,2},{5,5,7,7,5},{5,5,2,5,5},{5,5,2,2,2},{7,1,2,4,7}
};

__attribute__((noinline)) static void rect(const thd_tile_t *r,int x,int y,int w,int h,int c,int alpha)
{
    if (y>=r->y+r->h || y+h<=r->y || x>=r->x+r->w || x+w<=r->x) return;
    int x0=high(x,r->x),x1=low(x+w,r->x+r->w);
    int y0=high(y,r->y),y1=low(y+h,r->y+r->h);
    for (int j=y0;j<y1;j++) {
        uint16_t *out=r->rgb+(j-r->y)*r->stride;
        for (int i=x0;i<x1;i++) {
            uint16_t *p=out+(i-r->x);
            *p=alpha==32?(uint16_t)c:mix(*p,c,alpha);
        }
    }
}

__attribute__((noinline)) static void glyph(const thd_tile_t *r,int x,int y,int ch,int c,int s)
{
    for (int j=0;j<5;j++) {
        if (y+(j+1)*s<=r->y || y+j*s>=r->y+r->h) continue;
        int row=digits[ch][j];
        for (int i=0;i<3;i++) if (row&(4>>i))
            rect(r,x+i*s,y+j*s,s,s,c,32);
    }
}

static void label(const thd_tile_t *r,int x,int y,const char *str,int c)
{
    while (*str) {
        if (*str!=' ') glyph(r,x,y,*str-'A'+10,c,1);
        ++str;
        x+=4;
    }
}
static void number(const thd_tile_t *r,int x,int y,int val,int n,int c,int s)
{
    while (n-->0) {
        glyph(r,x+n*4*s,y,val%10,c,s);
        val/=10;
    }
}
static void tape(const thd_tile_t *r)
{
    int hdg=(sim.heading*360+8192)/16384%360;
    for (int i=0;i<2;i++) {
        int x=i?192:6;
        int value=i?sim.pos.y/M:sim.speed*36/10;
        int big=value>=1000;
        rect(r,x,6,42,23,INK,16);
        rect(r,x,6,42,1,MINT,30);
        rect(r,i?x+41:x,7,1,22,MINT,23);
        label(r,x+5,9,i?"ALT":"SPD",MINT);
        number(r,x+5,16,value,big?4:3,WHITE,2);
        for (int k=0;k<3;k++) rect(r,x+30+3*k,12-k,2,2+k,MINT,26);
    }
    for (int i=-7;i<=7;i++) {
        int k=(hdg+360)/5+i;
        int x=CX+k*2*5-(hdg+360)*2;
        if (x<58 || x>182 || abs(x-CX)<17) continue;
        int len=k%3?4:8;
        rect(r,x,7,2,len+1,INK,23);
        rect(r,x,7,1,len,PALE,32);
    }
    rect(r,105,5,30,15,INK,20);
    number(r,109,8,hdg,3,WHITE,2);
    for (int j=0;j<4;j++) rect(r,CX-3+j,21+j,7-2*j,1,MINT,32);
}
static void radar(const thd_tile_t *r)
{
    enum { X=27,Y=212,R=20 };
    if (r->x>X+R+2) return;
    for (int y=high(-R,r->y-Y);y<=low(R,r->y+r->h-1-Y);y++) {
        for (int x=-R;x<=R;x++) {
            int d=x*x+y*y;
            if (d>R*R) continue;
            bool edge=d>=361,ray=y<0 && (abs(x)==-y/2);
            int c=edge || ray || !x || !y || (d>=88 && d<=103) ? MINT:INK;
            dot2(r,X+x,Y+y,c,edge?26:ray?16:c==INK?23:8);
        }
    }
    for (int i=0;i<FOES;i++) {
        if (sim.enemy[i].wait) continue;
        int x=hud.radar[i].x,y=hud.radar[i].y;
        if (pursuer()==i) {
            int c=sim.inbound||sim.gun_burst?RED:AMBER;
            for (int j=-4;j<=4;j++) for (int d=-1;d<=1;d+=2)
                dot2(r,X+x+j,Y+y+d*(4-abs(j)),c,32);
        }
        rect(r,X+x-2,Y+y-2,5,5,INK,17);
        rect(r,X+x-1,Y+y-1,3,3,i==sim.tracking?AMBER:RED,32);
    }
    if (sim.inbound) {
        int x=X+hud.incoming.x, y=Y+hud.incoming.y;
        rect(r,x-1,y-2,3,5,RED,32);
        rect(r,x,y-1,1,3,WHITE,32);
    }
    for (int j=0;j<=2;j++)
        rect(r,X-j,Y-2+j,1+j*2,1,WHITE,32);
    dot2(r,X,Y+1,WHITE,32);
}
static void counters(const thd_tile_t *r)
{
    rect(r,187,187,47,45,INK,21);
    label(r,191,190,"HP",sim.hull>1?MINT:RED);
    for (int i=0;i<HULL;i++)
        rect(r,207+i*8,190,7,5,sim.hull>1?MINT:RED,i<sim.hull?32:9);
    label(r,191,198,"MSL",sim.denied?RED:MINT);
    rect(r,207,199,23,3,MINT,9);
    rect(r,207,199,23*(RELOAD-sim.cooldown)/RELOAD,3,sim.cooldown?AMBER:MINT,32);
    rect(r,191,206,39,1,MINT,13);
    if (sim.trigger || sim.denied) {
        rect(r,187,175,47,11,INK,23);
        label(r,sim.denied?199:205,178,sim.denied?"RELOAD":"GUN",sim.denied?RED:AMBER);
    }
    rect(r,187,232,47,1,MINT,26);
    for (int i=-6;i<=6;i++) {
        dot2(r,196+i,214+abs(i)/2,MINT,32);
        if (abs(i)<4) dot2(r,196+i,220,MINT,32);
    }
    rect(r,195,211,3,9,MINT,32);
    number(r,207,211,sim.kills,3,WHITE,2);
    label(r,191,225,"AB",sim.boost?AMBER:MINT);
    for (int i=0;i<9;i++)
        rect(r,203+3*i,225,2,5,i*30<sim.heat ? AMBER:MINT,i*30<sim.heat?32:11);
}

static void reticle(const thd_tile_t *r)
{
    int x=hud.aim.x,y=hud.aim.y;
    if (sim.confirm) {
        for (int s=-1;s<=1;s+=2) for (int d=-1;d<=1;d+=2)
            for (int i=4;i<9;i++) {
                dot2(r,x+s*i,y+d*i+1,INK,24);
                dot2(r,x+s*i,y+d*i,WHITE,32);
            }
    }
    if (y+12<r->y || y-12>=r->y+r->h) return;
    for (int pass=0;pass<2;pass++) {
        int c=pass ? (sim.trigger?AMBER:PALE):INK;
        int a=pass?32:23;
        int off=pass?0:1;
        for (int s=-1;s<=1;s+=2) {
            for (int k=4;k<=(sim.tracking>=0?7:11);k++) dot2(r,x+s*k,y+off,c,a);
            for (int k=4;k<=(sim.tracking>=0?6:8);k++) dot2(r,x+off,y+s*k,c,a);
            for (int k=-2;k<=2;k++) dot2(r,x+s*5+off,y+k,c,a);
        }
        dot2(r,x+off,y+off,c,a);
    }
}

static void targets(const thd_tile_t *r)
{
    for (int i=0;i<FOES;i++) {
        if (!hud.seen[i]) continue;
        int x=hud.target[i].x,y=hud.target[i].y;
        int n=hud.rad[i];
        bool lock=sim.tracking==i,shot=sim.shot==i,ready=lock && sim.lock==LOCK_TICKS;
        if (y+n+14<r->y || y-n-12>=r->y+r->h) continue;
        int col=shot?GREEN:ready?AMBER:lock?PALE:RED;
        for (int a=-1;a<=1;a+=2) for (int b=-1;b<=1;b+=2) {
            int px=x+a*n,py=y+b*n;
            int len=lock ? 6:4;
            int lx=px-(a>0?len-1:0),ly=py-(b>0?len-1:0);
            rect(r,lx-1,py-1,len+2,3,INK,17);
            rect(r,px-1,ly-1,3,len+2,INK,17);
            rect(r,lx,py,len,1,col,32);
            rect(r,px,ly,1,len,col,32);
        }
        if (sim.enemy[i].hp<FOE_HP) {
            rect(r,x-10,y+n+1,21,4,INK,24);
            for (int k=0;k<sim.enemy[i].hp;k++)
                rect(r,x-9+k*4,y+n+2,3,2,AMBER,32);
        }
        bool decoy=sim.enemy[i].flare_time>0;
        if (lock || shot || decoy) {
            rect(r,x-11,y-n-11,23,9,INK,24);
            if (decoy) label(r,x-9,y-n-9,"FLARE",AMBER);
            else label(r,x-(shot||ready?7:9),y-n-9,shot?"SHOT":ready?"LOCK":"TRACK",col);
            if (lock) rect(r,x-10,y-n-3,sim.lock*21/LOCK_TICKS,1,col,32);
            if (sim.enemy[i].hp<FOE_HP) n+=4;
            rect(r,x-19,y+n+2,39,8,INK,24);
            label(r,x-17,y+n+4,"F",PALE);
            number(r,x-13,y+n+4,is_f15(i)?15:16,2,PALE,1);
            for (int k=0;k<sim.enemy[i].flares;k++)
                rect(r,x-4,y+n+4+k*3,2,2,sim.enemy[i].flare_cd?PALE:AMBER,32);
            number(r,x+2,y+n+4,clamp(hud.range[i],0,999),3,WHITE,1);
            label(r,x+14,y+n+4,"M",col);
        }
    }
}
static void warning(const thd_tile_t *r)
{
    if (sim.hit || sim.down) {
        int a=sim.down?24:clamp(sim.hit,0,30);
        int age=HIT_TIME-sim.hit;
        if (age<9) rect(r,0,0,240,240,age<3?0xff71:0xf229,(9-age)*2);
        for (int i=0;i<11;i++) {
            rect(r,i,0,1,240,RED,a);
            rect(r,239-i,0,1,240,RED,a);
            rect(r,11,i,218,1,RED,a);
            rect(r,11,239-i,218,1,RED,a);
            a=a*7/8;
        }
    }
    if (sim.down) {
        rect(r,0,0,240,240,INK,13);
        rect(r,57,92,126,51,INK,27);
        rect(r,57,92,126,1,RED,32);
        rect(r,57,142,126,1,RED,32);
        label(r,95,99,"AIRCRAFT LOST",RED);
        label(r,97,115,"KILLS",MINT);
        number(r,122,112,sim.kills,3,WHITE,2);
        label(r,97,131,"RESTART IN",MINT);
        number(r,139,131,(sim.down+49)/50,1,WHITE,1);
        return;
    }
    if (r->y>=79 || r->y+r->h<=34) return;
    if (pursuer()<0) {
        if (sim.hit) {
            rect(r,67,37,106,27,0x3001,28);
            rect(r,67,37,106,2,RED,32);
            const char *msg=sim.hit_by_gun?"GUN HIT":"MISSILE HIT";
            int x=sim.hit_by_gun?93:77;
            for (;*msg;msg++,x+=8) if (*msg!=' ') glyph(r,x,42,*msg-'A'+10,WHITE,2);
            for (int k=0;k<HULL;k++) {
                rect(r,85+k*24,56,22,4,k<sim.hull?MINT:RED,k<=sim.hull?32:9);
                if (k==sim.hull) rect(r,85+k*24,56,22*(HIT_TIME-sim.hit)/HIT_TIME,4,INK,28);
            }
        } else if (sim.evaded) {
            rect(r,95,38,50,11,INK,27);
            label(r,105,41,"BREAK OK",GREEN);
        }
        return;
    }
    int c=sim.inbound||sim.gun_burst?RED:AMBER;
    int x=AFT_X,y=AFT_Y+(hud.rear?AFT_H:0);
    rect(r,x-2,AFT_Y-2,AFT_W+4,y-AFT_Y+17,INK,28);
    if (hud.rear) {
        int lo=high(AFT_X,r->x),hi=low(AFT_X+AFT_W,r->x+r->w);
        if (hi>lo) for (int j=high(AFT_Y,r->y);j<low(y,r->y+r->h);j++)
            memcpy(r->rgb+(j-r->y)*r->stride+(lo-r->x),
                   hud.rear+(j-AFT_Y)*AFT_W+(lo-AFT_X),2u*(hi-lo));
        if (sim.inbound) {
            int dx=clamp(hud.incoming.x,-5,5);
            int t=INBOUND_TICKS-sim.inbound;
            int sx=CX+9+dx*2,sy=AFT_Y+19+t/19;
            for (int i=0;i<9;i++)
                dot2(r,sx-i/2,sy-i/3,WHITE,30-i*3);
            for (int i=-3;i<=3;i++) for (int j=-3;j<=3;j++) {
                int d=i*i+j*j;
                if (d<=9) dot2(r,sx+i,sy+j,d<=1?0xfff0:0xfe05,32-3*d);
            }
        }
        rect(r,x,AFT_Y,15,7,INK,23);
        label(r,x+2,AFT_Y+1,"AFT",PALE);
        rect(r,x+AFT_W-15,AFT_Y,15,7,INK,23);
        label(r,x+AFT_W-13,AFT_Y+1,"F",PALE);
        number(r,x+AFT_W-9,AFT_Y+1,is_f15(pursuer())?15:16,2,PALE,1);
    }
    rect(r,x-1,AFT_Y-1,AFT_W+2,1,c,32);
    if (sim.inbound) {
        label(r,97,y+3,"MISSILE",WHITE);
        int tenths=(sim.inbound+4)/5;
        number(r,131,y+3,tenths/10,1,c,1);
        dot2(r,135,y+7,c,32);
        number(r,137,y+3,tenths%10,1,c,1);
    } else if (sim.gunner>=0) {
        label(r,105,y+3,sim.gun_burst?"GUN FIRE":"GUN AIM",c);
    } else label(r,103,y+3,"TAIL LOCK",c);
    for (int side=-1;side<=1;side+=2) {
        int k=CX+side*30;
        for (int i=-3;i<=3;i++) {
            int off=3-abs(i);
            dot2(r,k+side*off,y+5+i,c,32);
            dot2(r,k+side*(off+4),y+5+i,c,32);
        }
    }
    int bar=sim.inbound?sim.inbound*76/INBOUND_TICKS:sim.danger*76/TAIL_LOCK_TICKS;
    if (sim.gunner>=0) bar=sim.gun_burst?sim.gun_burst*76/GUN_BURST_TICKS:
                                     sim.gun_aim*76/GUN_AIM_TICKS;
    rect(r,x,y+10,AFT_W,3,c,9);
    rect(r,x,y+10,bar,3,c,32);
}

/* Replace only the compass area. Keep the sight and rear warning unobstructed. */
__attribute__((noinline)) static void shutdown_prompt(const thd_tile_t *r)
{
    int remaining=POWER_OFF_MS-hud.power_hold_ms;
    const char *text=remaining>0 ? "PWR OFF" : "RELEASE";
    rect(r,68,4,104,26,INK,31);
    int x=remaining>0 ? 85 : 93;
    for (int i=0;text[i];i++,x+=8)
        if (text[i]!=' ') glyph(r,x,9,text[i]-'A'+10,AMBER,2);
    if (remaining>0) {
        number(r,149,9,(remaining+999)/1000,1,WHITE,2);
        rect(r,74,23,92,3,AMBER,7);
        rect(r,74,23,(remaining*92+2999)/(POWER_OFF_MS-POWER_WARN_MS),3,AMBER,32);
    } else rect(r,74,23,92,3,AMBER,32);
}

void hud_draw(const thd_tile_t *r)
{
    targets(r);
    reticle(r);
    if (r->y<29) tape(r);
    if (r->y+r->h>174) {
        radar(r);
        if (r->x+r->w>186) counters(r);
        if (!sim.has_imu) {
            rect(r,55,222,24,10,INK,21);
            label(r,59,224,sim.unattended<100?"CAL":"AUTO",MINT);
        }
    }
    if (pursuer()>=0 || sim.hit || sim.evaded || sim.down) warning(r);
    if (hud.power_hold_ms>=POWER_WARN_MS && r->y<30) shutdown_prompt(r);
}
