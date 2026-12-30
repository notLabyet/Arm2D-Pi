/*
 * Copyright (c) 2009-2025 Arm Limited. All rights reserved.
 * SPDX-License-Identifier: Apache-2.0
 * RP2040 specialization of the 3D demo's __ThD_sim_prepare_frame and
 * fill_triangle_z_rgb565. Models stay in front of the near plane by design.
 */
#include "thd_raster.h"
#include <string.h>
#if defined(__ARMCC_VERSION)
#   include "hardware/divider.h"
#endif

typedef thd_projected_vertex_t vertex_t;
_Static_assert(THD_BANDS <= 15, "Band intervals use two nibbles");

static inline int min3(int a, int b, int c)
{
    int m = a < b ? a : b;
    return m < c ? m : c;
}
static inline int max3(int a, int b, int c)
{
    int m = a > b ? a : b;
    return m > c ? m : c;
}
static inline int edge(const vertex_t *a, const vertex_t *b, int x, int y)
{
    return (b->x - a->x) * (y - a->y) - (b->y - a->y) * (x - a->x);
}

/* Top bits of a reference identify the core(s) with samples in its box.
 * Keep original draw order at the seam, and allow arbitrary subtiles. */
enum { LEFT=0x4000, RIGHT=0x8000, FACE_INDEX=0x3fff };
_Static_assert(FLIGHT_WIDTH==240,"split-screen masks");

/* Count and scatter by band. Thin surfaces are two-sided. Reject an
 * inactive instance by its zero reciprocal depth before testing winding. */
static inline unsigned bands(const thd_mesh_t *m, unsigned i, int *lo, int *hi)
{
    const tri_t *t = m->tri + i;
    const vertex_t *a=m->v+t->i0, *b=m->v+t->i1, *c=m->v+t->i2;
    if (!a->z || !edge(a,b,c->x,c->y)) return false;
    int y0 = min3(a->y, b->y, c->y);
    int y1 = max3(a->y, b->y, c->y);
    int x0 = min3(a->x,b->x,c->x), x1 = max3(a->x,b->x,c->x);
    if (y1 < 2 || y0 > FLIGHT_HEIGHT*8-2 || x1 < 2 || x0 > FLIGHT_WIDTH*8-2)
        return 0;
    /* Both sample locations are 2 mod 4 in eighth-pixel coordinates. */
    if (((x0+1)>>2)>((x1-2)>>2) || ((y0+1)>>2)>((y1-2)>>2)) return 0;
    *lo = y0 <= 0 ? 0 : y0 / (FLIGHT_ROWS * 8);
    *hi = y1 >= FLIGHT_HEIGHT * 8 ? THD_BANDS - 1 : y1 / (FLIGHT_ROWS * 8);
    return (x0<=FLIGHT_WIDTH*4-2?LEFT:0) | (x1>=FLIGHT_WIDTH*4+2?RIGHT:0);
}

void thd_prepare_bands(thd_mesh_t *m)
{
    uint16_t at[THD_BANDS] = {0};
    uint32_t count = 0;
    int lo, hi;
    m->overflow = false;
    for (unsigned i = 0; i < m->face_count; ++i) {
        unsigned mask=bands(m,i,&lo,&hi);
        if (!mask) {
            m->ranges[i] = 0;
            continue;
        }
        m->ranges[i] = (uint16_t)(mask | (lo << 4) | (hi+1));
        for (int k = lo; k <= hi; ++k) ++at[k];
    }
    for (int k = 0; k < THD_BANDS; ++k) {
        unsigned size = at[k];
        at[k] = m->start[k] = (uint16_t)count;
        count += size;
    }
    if (count > m->capacity) {
        m->overflow = true;          /* Safe full scan if a larger mesh is substituted. */
        return;
    }
    m->start[THD_BANDS] = (uint16_t)count;
    for (unsigned i = 0; i < m->face_count; ++i) {
        unsigned range = m->ranges[i];
        uint16_t ref=(uint16_t)(i|(range&(LEFT|RIGHT)));
        for (unsigned k = (range>>4)&15; k < (range&15); ++k) m->indices[at[k]++] = ref;
    }
}

/* Both diagonal samples use absolute coordinates and the same reciprocal.
 * Test the edges before multiplying. Inside the triangle w1+w2 <= area,
 * so interpolation in Q14 cannot overflow even on an off-screen face. */
static void fill_triangle_z_rgb565(const thd_tile_t *tile, const thd_tile_t *second,
        const vertex_t *a,const vertex_t *b,const vertex_t *c, uint16_t colour,int bias)
{
    int area=edge(a,b,c->x,c->y);
    if (area<0) {
        const vertex_t *v=b; b=c; c=v; area=-area;
    }
    int xmin=min3(a->x,b->x,c->x),xmax=max3(a->x,b->x,c->x);
    if (xmax<tile->x*8+2 || xmin>(tile->x+tile->w)*8-2) return;
#if defined(__ARMCC_VERSION)
    hw_divider_divmod_u32_start(1u<<29,(unsigned)area);
#endif
    int ymin=min3(a->y,b->y,c->y), ymax=max3(a->y,b->y,c->y);
    int dx1=(c->y-a->y)*8,dx2=(a->y-b->y)*8;
    int dy1=(a->x-c->x)*8,dy2=(b->x-a->x)*8;
    int dz1=b->z-a->z,dz2=c->z-a->z;
    int z0=((a->z+bias)<<14)+8192;
#if defined(__ARMCC_VERSION)
    uint32_t inv=hw_divider_u32_quotient_wait();
#else
    uint32_t inv=(1u<<29)/(unsigned)area;
#endif
    for (int pass=0;pass<2;pass++) {
        const thd_tile_t *r=pass ? second:tile;
        int off=2+pass*4;
        int x0=(xmin+7-off)>>3,x1=(xmax-off)>>3;
        int y0=(ymin+7-off)>>3,y1=(ymax-off)>>3;
        if (x0<r->x) x0=r->x;
        if (x1>=r->x+r->w) x1=r->x+r->w-1;
        if (y0<r->y) y0=r->y;
        if (y1>=r->y+r->h) y1=r->y+r->h-1;
        if (x0>x1 || y0>y1) continue;
        int e1=edge(c,a,x0*8+off,y0*8+off);
        int e2=edge(a,b,x0*8+off,y0*8+off);
        for (int y=y0;y<=y1;y++) {
            int u=e1,v=e2;
            e1+=dy1; e2+=dy2;
            uint16_t *col=r->rgb+(y-r->y)*r->stride+x0-r->x;
            uint16_t *depth=r->z+(y-r->y)*r->w+x0-r->x;
            int x=0;
            while (x<=x1-x0 && (u|v|(area-u-v))<0) {
                u+=dx1; v+=dx2; ++x;
            }
            for (;x<=x1-x0 && (u|v|(area-u-v))>=0; x++) {
                int w1=(int)((u*inv)>>15),w2=(int)((v*inv)>>15);
                int z=(z0+dz1*w1+dz2*w2)>>14;
                if (z>depth[x]) {
                    depth[x]=(uint16_t)z;
                    col[x]=colour;
                }
                u+=dx1; v+=dx2;
            }
        }
    }
}

void thd_draw_band(const thd_mesh_t *m,const thd_tile_t *r,const thd_tile_t *second)
{
    int band=r->y/FLIGHT_ROWS;
    int first=m->overflow ? 0:m->start[band];
    int last=m->overflow ? m->face_count:m->start[band+1];
    unsigned mask=(r->x<FLIGHT_WIDTH/2?LEFT:0)|(r->x+r->w>FLIGHT_WIDTH/2?RIGHT:0);
    for (int j=first;j<last;j++) {
        int i=j;
        if (!m->overflow) {
            unsigned ref=m->indices[j];
            if (!(ref&mask)) continue;
            i=ref&FACE_INDEX;
        }
        const tri_t *t=&m->tri[i];
        if (m->overflow) {
            int lo,hi;
            if (!bands(m,i,&lo,&hi) || band<lo || band>hi) continue;
        }
        const vertex_t *a=m->v+t->i0,*b=m->v+t->i1,*c=m->v+t->i2;
        /* Exact /3 for values 0..94, with no M0 software divide. */
        int shade=((a->light+b->light+c->light+1)*171)>>9;
        fill_triangle_z_rgb565(r,second,a,b,c,m->palette[t->material][shade],t->bias);
    }
}
