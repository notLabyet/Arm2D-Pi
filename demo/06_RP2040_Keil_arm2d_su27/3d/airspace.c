/* SPDX-License-Identifier: Apache-2.0
 * Project a seamless azimuth/elevation panorama and a tiled sea plane.
 * Screen-aligned eight-pixel spans keep all ROI boundaries bit identical. */
#include "airspace.h"
#include "flight_sim.h"
#if defined(__ARMCC_VERSION)
# include "hardware/divider.h"
#endif
#include "flight_sky.inc"

typedef struct { int u,v; } uv_t;
enum { SPAN=8 };
static basis_t level;
static int origin_x,origin_z,alt;
static int sy,cy,azimuth;

static inline int quotient(int a,int b)
{
#if defined(__ARMCC_VERSION)
    hw_divider_divmod_u32_start((uint32_t)a,(uint32_t)b);
    return (int)hw_divider_u32_quotient_wait();
#else
    return a/b;
#endif
}

void airspace_prepare(basis_t cam,int yaw,vec_t p)
{
    origin_x=p.x;
    origin_z=p.z;
    alt=p.y;
    azimuth=yaw;
    sy=sine(yaw);
    cy=cosine(yaw);
    basis_t h=attitude(yaw,0,0);
    level=(basis_t){local(h,cam.r),local(h,cam.u),local(h,cam.f)};
}

static inline vec_t ray(int x,int y)
{
    int u=2*(x-CX)+1,v=2*(CY-y)-1;
    return (vec_t){(level.r.x*u+level.u.x*v+level.f.x*2*FOCAL)>>11,
                   (level.r.y*u+level.u.y*v+level.f.y*2*FOCAL)>>11,
                   (level.r.z*u+level.u.z*v+level.f.z*2*FOCAL)>>11};
}

static inline int angle(int a,int b)
{
    return a>b ? 8192-atan_lut[quotient(b*512,a)] : atan_lut[quotient(a*512,b)];
}

/* Angle units are one sixteenth of a panorama texel. A small LUT for
 * sqrt(1+t*t) avoids square roots in the inverse sky projection. */
static uv_t sky(vec_t d)
{
    static const uint16_t norm[65]={4096,4096,4098,4100,4104,4108,4114,4120,4128,4136,4146,4156,4167,4180,4193,4207,4222,4238,4255,4273,4291,4311,4331,4352,4375,4397,4421,4446,4471,4497,4524,4551,4579,4608,4638,4668,4700,4731,4764,4797,4830,4864,4899,4935,4971,5007,5044,5082,5120,5159,5198,5237,5278,5318,5359,5401,5443,5485,5528,5571,5615,5658,5703,5748,5793};
    int x=abs(d.x),z=d.z>0 ? d.z : 1;
    int a=x>z ? x:z, b=x>z ? z:x;
    int k=quotient(b*512,a);
    int az=x>z ? 8192-atan_lut[k]:atan_lut[k];
    int h=(a*norm[(k+4)>>3])>>12;
    int el=angle(d.y>0 ? d.y:0,h);
    return (uv_t){azimuth*2+(d.x<0?-az:az),el<5119 ? el:5119};
}

/* Q9 texels. Compress only the last few rays before the horizon where the
 * sea already has >90% haze. A texel spans 8 m on the finest map. */
static uv_t sea(vec_t d)
{
    int down=-d.y;
    int inv=quotient(alt*256,down>118?down:118);
    int x=mul(d.x,cy)+mul(d.z,sy), z=mul(d.z,cy)-mul(d.x,sy);
    return (uv_t){origin_x+((x*inv)>>8),origin_z+((z*inv)>>8)};
}

static void span(uint16_t *dst,int left,int right,int x0,uv_t a,uv_t b,int down,int shine)
{
    int du=(b.u-a.u),dv=(b.v-a.v);
    int u=a.u*SPAN+du*left,v=a.v*SPAN+dv*left;
    if (down<=0) {
        if (right-left==SPAN) {
            uint16_t *d=dst+x0;
            for (int i=0;i<SPAN;i++) {
                d[i]=sky_ramp[sky_tex[v>>7][(u>>7)&2047]];
                u+=du; v+=dv;
            }
        } else for (int i=left;i<right;i++) {
            dst[x0+i]=sky_ramp[sky_tex[v>>7][(u>>7)&2047]];
            u+=du; v+=dv;
        }
    } else {
        int mist=clamp(32-((down*49)>>11),0,31);
        const uint16_t *pal=sea_ramp[mist];
        int shift=down<340?4:down<904?2:0;
        const uint8_t *map=shift==4?land_64:shift ? land_256:land_tex;
        int bits=10-shift,mask=(1<<bits)-1;
        if (!shine && right-left==SPAN) {
            /* Full 8-pixel strips dominate. Use a row mask to avoid two
             * dependent shifts per v coordinate. Partial spans use the
             * general loop, including mixed horizon and glint samples. */
            int row_mask=mask<<bits;
            uint16_t *d=dst+x0;
            for (int i=0;i<SPAN;i++) {
                unsigned pos=((v>>(2+2*shift))&row_mask) | ((u>>(12+shift))&mask);
                d[i]=pal[map[pos]];
                u+=du; v+=dv;
            }
            return;
        }
        for (int i=left;i<right;i++) {
            unsigned pos=(((v>>(12+shift))&mask)<<bits) | ((u>>(12+shift))&mask);
            unsigned index=map[pos];
            uint16_t c=pal[index];
            if (shine) {
                /* Warm sky reflection on exposed water, dim in the troughs. */
                const uint32_t mask565=0x07e0f81fu;
                uint32_t k=(shine*spec_strength[index])>>5;
                uint32_t base=(c|((uint32_t)c<<16))&mask565;
                uint32_t sun=0x0700f01au;
                uint32_t rgb=((base*(32-k)+sun*k)>>5)&mask565;
                c=(uint16_t)(rgb|(rgb>>16));
            }
            dst[x0+i]=c;
            u+=du; v+=dv;
        }
    }
}

void airspace_draw(const thd_tile_t *r)
{
    for (int row=0;row<r->h;row++) {
        int y=r->y+row;
        uint16_t *out=r->rgb+row*r->stride;
        int x=r->x&~(SPAN-1);
        vec_t a=ray(x,y);
        uv_t p=a.y>=0 ? sky(a):sea(a);
        for (;x<r->x+r->w;x+=SPAN) {
            vec_t b=ray(x+SPAN,y);
            uv_t q=b.y>=0 ? sky(b):sea(b);
            int lo=r->x>x?r->x-x:0,hi=x+SPAN<=r->x+r->w?SPAN:r->x+r->w-x;
            if ((a.y<0)==(b.y<0)) {
                int down=a.y<0 ? -(a.y+b.y)/2:0;
                int shine=0;
                if (down>430 && down<1850) {
                    int u=(a.x+b.x)/2,v=(a.z+b.z)/2;
                    int sx=mul(u,cy)+mul(v,sy),sz=mul(v,cy)-mul(u,sy);
                    if (sz>0) {
                        int err=4*abs(sx-sz/3)+abs(down-sz*3/10);
                        int k=clamp(32-(err>>5),0,32);
                        shine=(k*k)>>5;
                    }
                }
                span(out,lo,hi,x-r->x,p,q,down,shine);
            } else {
                /* Split the one span straddling the true rolled horizon. */
                uv_t l=a.y>=0?p:sky(a),h=b.y>=0?q:sky(b);
                for (int i=lo;i<hi;i++) {
                    if (a.y*(SPAN-i)+b.y*i>=0)
                        span(out,i,i+1,x-r->x,l,h,0,0);
                    else out[x+i-r->x]=sea_ramp[31][0];
                }
            }
            a=b;
            p=q;
        }
    }
}
