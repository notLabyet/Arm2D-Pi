/* SPDX-License-Identifier: Apache-2.0
 * Arm-2D / ThD frame preparation and two-sample, band-local composition. */
#include "flight_sim.h"
#include "thd_raster.h"
#include "airspace.h"
#include "hud.h"
#include <string.h>
#if defined(__ARMCC_VERSION)
# include "hardware/divider.h"
#endif

typedef struct {
    int16_t x,y,z;
    uint8_t joint;
    int8_t nx,ny,nz;
} part_vertex_t;
#include "flight_model.inc"

enum { VCOUNT=BODY_V+F15_V+2*F16_V, REFS=4608,
       SIZE=FLIGHT_WIDTH*FLIGHT_ROWS };
_Static_assert(BODY_F<16384,"high bits of reference reserved for tile masks");
_Static_assert(FOES==3 && F15_FAR_V<=(int)F15_V && F16_FAR_V<=(int)F16_V,"opponent slots");
_Static_assert(F15_F<=(int)BODY_F && F16_F<=(int)BODY_F,"band workspace");
typedef struct {
    const part_vertex_t *vertices;
    const tri_t *faces;
    int nv,nf;
} shape_t;
#define SHAPE(tag, name) { tag##_model,tag##_tris,name##_V,name##_F }
static const shape_t shapes[][2]={
    {SHAPE(f16,F16),SHAPE(f16_far,F16_FAR)},
    {SHAPE(f15,F15),SHAPE(f15_far,F15_FAR)}
};
#undef SHAPE
static thd_mesh_t opponents[FOES];
static thd_projected_vertex_t pts[VCOUNT];
static uint16_t indices[REFS];
static union {
    uint16_t ranges[BODY_F];
    struct { uint16_t z[2][SIZE],rgb[2][SIZE]; } samples;
} scratch;
static thd_mesh_t mesh={
    .v=pts,.tri=tris,.palette=palette,.indices=indices,.ranges=scratch.ranges,
    .face_count=BODY_F,.capacity=REFS
};
static struct { int sn,cs; } hinge[7];

static void controls(void)
{
    for (int i=0;i<2;i++) {
        int side=i?1:-1;
        /* A rising right flaperon drops the right wing. Pulling back raises
         * both trailing edges of the stabilators. The fin tabs move together. */
        int angle[3]={side*sim.stick_x*6,
                      clamp(sim.stick_y*6+side*sim.stick_x*3,-1660,1660),
                      sim.stick_z*6};
        for (int k=0;k<3;k++) {
            int j=1+2*k+i;
            hinge[j].sn=sine(angle[k]);
            hinge[j].cs=cosine(angle[k]);
        }
    }
}

/* Rounded-up reciprocals give exact truncating division for these
 * bounded mesh and normal values, without software IDIV per vertex. */
static inline int hundred(int n)
{
    int a=(abs(n)*5243)>>19;
    return n<0?-a:a;
}
static inline int thousand(int n)
{
    int a=(abs(n)*67109)>>26;
    return n<0?-a:a;
}

static vec_t deflect(const part_vertex_t *p,vec_t *n)
{
    int j=p->joint;
    vec_t v={p->x,p->y,p->z};
    if (!j) return v;
    int s=hinge[j].sn,c=hinge[j].cs;
    if (j<5) {
        int z0=j<=2 ? -244-hundred(abs(v.x)*17) : -462;
        int y0=j<=2 ? 16-thousand((abs(v.x)-115)*38) : 1-thousand((abs(v.x)-116)*55);
        v.y=y0+mul(c,p->y-y0)-mul(s,p->z-z0);
        v.z=z0+mul(s,p->y-y0)+mul(c,p->z-z0);
        n->y=mul(c,p->ny)-mul(s,p->nz);
        n->z=mul(s,p->ny)+mul(c,p->nz);
    } else {
        int z0=-436-hundred(v.y*15);
        int x0=(j==5?-1:1)*(96+v.y*13/100);
        v.x=x0+mul(c,p->x-x0)-mul(s,p->z-z0);
        v.z=z0+mul(s,p->x-x0)+mul(c,p->z-z0);
        n->x=mul(c,p->nx)-mul(s,p->nz);
        n->z=mul(s,p->nx)+mul(c,p->nz);
    }
    return v;
}

static void project(int first,int count,const part_vertex_t *source,basis_t axes,vec_t centre,basis_t cam)
{
    /* Concatenate view and model before transforming the mesh. */
    basis_t b={local(cam,axes.r),local(cam,axes.u),local(cam,axes.f)};
    vec_t sun=local(axes,(vec_t){7230,13000,-6800});
    for (int i=0;i<count;i++) {
        const part_vertex_t *p=source+i;
        vec_t n={p->nx,p->ny,p->nz};
        vec_t v=add(centre,world(b,deflect(p,&n)));
#if defined(__ARMCC_VERSION)
        hw_divider_divmod_u32_start(FOCAL*8u*65536u,(unsigned)v.z);
#endif
        int shade=clamp(14+hundred(dot(n,sun)*14+n.y*5),0,31);
#if defined(__ARMCC_VERSION)
        int inv=(int)hw_divider_u32_quotient_wait();
#else
        int inv=FOCAL*8*65536/v.z;
#endif
        pts[first+i]=(thd_projected_vertex_t){
            CX*8+((v.x*inv+32768)>>16),CY*8-((v.y*inv+32768)>>16),
            (uint16_t)(inv>>1),(uint16_t)shade};
    }
}

/* A small tracking mirror appears only during a rear attack. Reuse the
 * first enemy instance and both sample buffers before preparing the main
 * view. Only the resolved 76x26 colour tile survives the frame boundary. */
static const uint16_t *rear_view(void)
{
    static uint16_t mirror[AFT_H*AFT_W];
    int i=pursuer();
    if (i<0) return NULL;
    const foe_t *a=sim.enemy+i;
    const shape_t *shape=&shapes[is_f15(i)][0];
    thd_mesh_t rear={.v=pts,.tri=shape->faces,.palette=palette,
                     .face_count=shape->nf,.overflow=true};
    int yaw=(sim.heading+TURN/2)&(TURN-1);
    basis_t cam=attitude(yaw,110-sim.pitch,-sim.bank/3);
    cam.r=scale(cam.r,-ONE);
    vec_t v=local(cam,a->p);
    if (a->wait || v.z<26*M || abs(v.x)>v.z || abs(v.y)>v.z) return NULL;
    int zoom=clamp(v.z/3,55*M,80*M);
    int x=clamp(v.x*zoom/v.z/6,-3*M,3*M);
    int y=clamp(v.y*zoom/v.z/8-M/2,-M,0);
    project(0,shape->nv,shape->vertices,a->basis,(vec_t){x,y,zoom},cam);
    enum { Y0=CY-AFT_H/2 };
    airspace_prepare(cam,yaw,sim.pos);
    thd_tile_t sky={mirror,NULL,AFT_X,Y0,AFT_W,AFT_H,AFT_W};
    airspace_draw(&sky);
    for (int sy=Y0;sy<Y0+AFT_H;) {
        int rows=FLIGHT_ROWS-sy%FLIGHT_ROWS;
        if (rows>Y0+AFT_H-sy) rows=Y0+AFT_H-sy;
        thd_tile_t u={scratch.samples.rgb[0],scratch.samples.z[0],AFT_X,sy,
                      AFT_W,rows,AFT_W},w=u;
        w.rgb=scratch.samples.rgb[1];
        w.z=scratch.samples.z[1];
        memset(u.z,0,2*AFT_W*rows);
        memset(w.z,0,2*AFT_W*rows);
        thd_draw_band(&rear,&u,&w);
        for (int j=0;j<rows;j++) for (int i=0;i<AFT_W;i++) {
            int k=j*AFT_W+i;
            int pos=(sy-Y0+j)*AFT_W+i;
            uint16_t bg=mirror[pos];
            uint16_t a0=u.z[k]?u.rgb[k]:bg,b0=w.z[k]?w.rgb[k]:bg;
            mirror[pos]=(a0&b0)+(((a0^b0)&0xf7deu)>>1);
        }
        sy+=rows;
    }
    return mirror;
}

static void draw_meshes(thd_tile_t *a,thd_tile_t *b)
{
    thd_draw_band(&mesh,a,b);
    for (int i=0;i<FOES;i++)
        if (opponents[i].face_count) thd_draw_band(opponents+i,a,b);
}

/* Test the solar disc against both depth samples before releasing either
 * worker. Reuse the band scratch so visibility is independent of draw order. */
static int sunlight_coverage(int x,int y)
{
    int left=clamp(x-4,0,FLIGHT_WIDTH),right=clamp(x+4,0,FLIGHT_WIDTH);
    int top=clamp(y-4,0,FLIGHT_HEIGHT),bottom=clamp(y+4,0,FLIGHT_HEIGHT);
    int w=right-left,blocked=0;
    if (!w) return 0;
    while (top<bottom) {
        int h=clamp(FLIGHT_ROWS-top%FLIGHT_ROWS,1,bottom-top);
        thd_tile_t a={scratch.samples.rgb[0],scratch.samples.z[0],left,top,w,h,w},b=a;
        b.rgb=scratch.samples.rgb[1];
        b.z=scratch.samples.z[1];
        memset(a.z,0,2*w*h);
        memset(b.z,0,2*w*h);
        draw_meshes(&a,&b);
        for (int i=0;i<w*h;i++) blocked+=(a.z[i]!=0)+(b.z[i]!=0);
        top+=h;
    }
    return blocked; /* 0..128 samples */
}

static lens_source_t sunlight(void)
{
    /* The sun in sky.py is centred in texel (106,92), 2048 texels per turn.
     * Use the camera axes only. A light at infinity has no parallax. */
    vec_t s=local(sim.cam,attitude(106*8+4,92*8+4,0).f);
    if (s.z<ONE*3/4) return (lens_source_t){0};
    int dx=s.x*(FOCAL*2)/s.z,dy=-s.y*(FOCAL*2)/s.z;
    int dist=abs(dx)>abs(dy)?abs(dx):abs(dy);
    int edge=clamp((264-dist)*6,0,256);
    int gain=(edge*(256-((dx*dx+dy*dy)>>8)))>>8;
    if (gain<4) return (lens_source_t){0};
    int blocked=sunlight_coverage(CX+(dx>>1),CY+(dy>>1));
    return (lens_source_t){dx,dy,(gain*(128-blocked))>>7};
}

void flight_prepare(uint32_t ms,flight_input_t input)
{
    flight_advance(ms,input);
    controls();
    const uint16_t *rear=rear_view();
    project(0,BODY_V,model,sim.plane,sim.offset,sim.cam);
    thd_prepare_bands(&mesh);
    int first=BODY_V,used=mesh.overflow?0:mesh.start[THD_BANDS];
    for (int i=0;i<FOES;i++) {
        const foe_t *a=sim.enemy+i;
        vec_t p=view(a->p);
        thd_mesh_t *m=opponents+i;
        m->face_count=0;
        /* Preserve near misses while keeping the entire model in front
         * of the projection plane. Unused slots cost no band scan. */
        if (a->wait || p.z<23*M || abs(p.x)>p.z+12*M || abs(p.y)>p.z+12*M)
            continue;
        bool twin=is_f15(i);
        const shape_t *shape=&shapes[twin][p.z>(twin?180:150)*M];
        project(first,shape->nv,shape->vertices,a->basis,p,sim.cam);
        *m=(thd_mesh_t){
            .v=pts+first,.tri=shape->faces,.palette=palette,.indices=indices+used,
            .ranges=scratch.ranges,.face_count=shape->nf,.capacity=REFS-used
        };
        thd_prepare_bands(m);
        first+=shape->nv;
        if (!m->overflow) used+=m->start[THD_BANDS];
    }
    airspace_prepare(sim.cam,sim.cam_yaw,sub(sim.pos,world(sim.cam,sim.offset)));
    hud_prepare(rear,sunlight(),input.power_hold_ms);
}

static void planes(const thd_tile_t *r)
{
    int bin=r->y/FLIGHT_ROWS;
    bool any=mesh.overflow || mesh.start[bin]!=mesh.start[bin+1];
    for (int i=0;i<FOES && !any;i++) {
        const thd_mesh_t *m=opponents+i;
        any=m->face_count && (m->overflow || m->start[bin]!=m->start[bin+1]);
    }
    if (!any) return;
    int base=r->x*FLIGHT_ROWS;
    thd_tile_t a=*r,b=*r;
    a.stride=b.stride=r->w;
    a.rgb=scratch.samples.rgb[0]+base;
    b.rgb=scratch.samples.rgb[1]+base;
    b.z=scratch.samples.z[1]+base;
    memset(b.z,0,r->h*r->w*2u);
    draw_meshes(&a,&b);
    for (int y=0;y<r->h;y++) {
        uint16_t *dst=r->rgb+y*r->stride;
        for (int x=0;x<r->w;x++) {
            int i=y*r->w+x;
            if (!(a.z[i]|b.z[i])) continue;
            uint16_t u=a.z[i]?a.rgb[i]:dst[x],v=b.z[i]?b.rgb[i]:dst[x];
            dst[x]=(u&v)+(((u^v)&0xf7deu)>>1);
            if (b.z[i]>a.z[i]) a.z[i]=b.z[i];
        }
    }
}

bool flight_draw(void *dst,uint32_t stride,int x,int y,int w,int h)
{
    if (!dst || ((uintptr_t)dst&1u) || x<0 || y<0 || w<=0 || h<=0 ||
        w>FLIGHT_WIDTH-x || h>FLIGHT_HEIGHT-y || stride<(unsigned)w*2 ||
        stride>65534 || (stride&1u)) return false;
    while (h) {
        int rows=FLIGHT_ROWS-y%FLIGHT_ROWS;
        if (rows>h) rows=h;
        thd_tile_t r={dst,scratch.samples.z[0]+x*FLIGHT_ROWS,x,y,w,rows,(int)stride/2};
        memset(r.z,0,w*rows*sizeof(*r.z));
        airspace_draw(&r);
        hud_trails(&r);
        planes(&r);
        hud_effects(&r);
        hud_draw(&r);
        h-=rows;
        y+=rows;
        if (h) dst=(uint8_t *)dst+rows*stride;
    }
    return true;
}
