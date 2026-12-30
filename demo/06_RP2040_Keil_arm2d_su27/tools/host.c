/* Native replay harness. Exactly the same C renderer and QMI filter as MDK. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#ifdef _WIN32
# include <io.h>
# include <fcntl.h>
#endif
#include "../3d/su27.c"

enum { W=FLIGHT_WIDTH,H=FLIGHT_HEIGHT,STRIDE=W+9 };
static uint16_t image[H][W],copy[H][STRIDE];
static int peak;
static void test_sunlight(void)
{
    flight_reset();
    for (int i=0;i<FOES;i++) sim.enemy[i].wait=100;
    flight_input_t in={.valid=true};
    flight_prepare(0,in);
    lens_source_t start=sunlight();
    assert(abs(start.dx-136)<5 && abs(start.dy+188)<5);
    assert(start.gain>0 && start.gain<256);
    sim.cam=attitude(852+TURN/2,0,0);
    assert(!sunlight().gain);
    sim.cam=attitude(852+1700,740,0);
    assert(!sunlight().gain);

    /* Move the silhouette through the disc at the split between cores.
     * Both the full scan and the normal band lists must see the same eclipse. */
    sim.cam_yaw=852;
    sim.cam=sim.plane=attitude(852,740,0);
    flight_prepare(0,in);
    lens_source_t centre=sunlight();
    assert(!centre.dx && !centre.dy && centre.gain==256);
    bool partial=false,hidden=false;
    for (int i=-12;i<=12;i++) {
        sim.offset.y=i*8;
        flight_prepare(0,in);
        int gain=sunlight().gain;
        assert(gain>=0 && gain<=256 && !mesh.overflow);
        mesh.overflow=true;
        assert(sunlight().gain==gain);
        mesh.overflow=false;
        partial|=gain>0 && gain<256;
        hidden|=!gain;
    }
    assert(partial && hidden);
    flight_reset();
}

static void test_sensor(void)
{
    uint32_t ms=UINT32_MAX-122u;
    int16_t raw[6]={0,0,2048,0,0,0};
    flight_motion_reset();
    for (int i=0;i<15;i++) assert(flight_motion_sample(ms+=20,raw));
    assert(!flight_motion_read(ms).valid);
    assert(flight_motion_sample(ms+=20,raw));
    assert(flight_motion_read(ms).valid && !flight_motion_read(ms).bank);
    assert(!flight_motion_sample(ms,raw));
    for (int i=-1;i<=1;i+=2) {
        raw[0]=-i*640; raw[1]=i*680; raw[2]=1800; raw[5]=i*950;
        for(int j=0;j<40;j++) assert(flight_motion_sample(ms+=20,raw));
        flight_input_t in=flight_motion_read(ms);
        assert(in.bank*i< -180 && in.pitch*i>180 && in.rudder*i< -160);
    }
    assert(!flight_motion_read(ms+250).valid);
    flight_motion_reset();
}

static void compare(int w,int h)
{
    memset(copy,0xe7,sizeof copy);
    for (int y=(H-1)/h*h;y>=0;y-=h)
        for (int x=(W-1)/w*w;x>=0;x-=w)
            assert(flight_draw(&copy[y][x],2*STRIDE,x,y,w>W-x?W-x:w,h>H-y?H-y:h));
    for (int y=0;y<H;y++) {
        assert(!memcmp(copy[y],image[y],W*2));
        for (int x=W;x<STRIDE;x++) assert(copy[y][x]==0xe7e7);
    }
}

/* Exercise the real HUD on the split between both workers. Keep the flight
 * state fixed so release must restore the original compass exactly. */
static void test_power_prompt(void)
{
    static const int holds[]={0,4999,5000,6000,7000,7999,8000,0};
    static uint16_t baseline[30][W];
    flight_reset();
    for (unsigned i=0;i<sizeof holds/sizeof *holds;i++) {
        flight_input_t in={.valid=true,.power_hold_ms=(uint16_t)holds[i]};
        flight_prepare(0,in);
        assert(flight_draw(image,2*W,0,0,W,H));
        compare(120,16);
        compare(47,23);
        if (!i) memcpy(baseline,image,sizeof baseline);
        assert((memcmp(baseline,image,sizeof baseline)==0)==(holds[i]<5000));
        if (holds[i]>=5000) {
            int fill=0;
            for (int x=74;x<166;x++) fill+=image[23][x]==0xfecd;
            assert(fill==(holds[i]==8000 ? 92 : ((8000-holds[i])*92+2999)/3000));
        }
    }
}

/* The demo motion goes through the same accelerometer calibration and filter.
 * Mode 0 corresponds to an absent sensor, for UF2 verification. */
static flight_input_t input(int ms,int mode)
{
    if (!mode) return (flight_input_t){.boost=ms==2000,.missile=ms==800 || ms==3400,.gun=ms>=1400 && ms<2600};
    if (mode==4 || mode==7) return (flight_input_t){.valid=true};
    if (mode==8) {
        /* Six-second climbing turn past the sun. Only stick demands change,
         * so the normal chase camera follows the bank and levels out. */
        int t=clamp(ms,0,6000);
        int bank=t<800 ? -mul(sine(t*TURN/1600),55) :
                         mul(sine((t-800)*TURN/10400),200);
        return (flight_input_t){.valid=true,.bank=bank,
                                .pitch=mul(sine(t*TURN/12000),244)};
    }
    if (mode==6) return (flight_input_t){.valid=true,.missile=ms==2020 ||
                   (ms>3200 && sim.guided_count==1 && sim.lock==LOCK_TICKS)};
    if (mode==2) return (flight_input_t){.bank=mul(sine(ms*7),256),
        .pitch=mul(cosine(ms*4),256),.rudder=mul(sine(ms*5),256),
        .valid=true,.boost=(ms%1740==0),.gun=(ms%1360<940),.missile=(ms%1520==0)};
    if (mode==3) return (flight_input_t){.valid=true};
    if (mode==5) {
        /* A short cannon burst, a single double-tap, then an IMU break. */
        int bank=ms<5580?0:ms<6680?874:ms<7820?-540:0;
        int16_t raw[6]={0,-bank,2048-bank*bank/4096,0,0,0};
        flight_motion_sample(ms,raw);
        flight_input_t in=flight_motion_read(ms);
        in.gun=ms>=380 && ms<580;
        in.missile=ms==1000;
        return in;
    }
    int t=ms-2120;
    int bank=t<0 ? 0 : t<950 ? 622 : t<2400 ? -680 : t<3330 ? 480 :
             t<4550 ? 0 : t<5680 ? 810 : t<6980 ? -742 : t<7870 ? 276 : 0;
    int pitch=t<0 ? 0:t<850 ? 267:t<2050 ? -385:t<3190 ? 326:
              t<4210 ? 0:t<5120 ? -231:t<6380 ? 492:t<7780 ? -218:0;
    int16_t raw[6]={-pitch,-bank,2048-(pitch*pitch+bank*bank)/4096,0,0,0};
    flight_motion_sample(ms,raw);
    flight_input_t in=flight_motion_read(ms);
    in.boost=(ms==1960 || ms==6900);
    in.gun=(ms>=380 && ms<580) || (ms>=1700 && ms<2920) ||
           (ms>=4350 && ms<6100) || (ms>=9700 && ms<10900);
    in.missile=(ms==1000 || ms==3900 || ms==7540);
    return in;
}

int main(int argc,char **argv)
{
    int count=argc>1?atoi(argv[1]):1;
    int step=argc>2?atoi(argv[2]):40;
    int mode=argc>3?atoi(argv[3]):1;
    int verify=argc>4?atoi(argv[4]):0;
    assert(step>0 && step%20==0);
#ifdef _WIN32
    _setmode(1,_O_BINARY);
#endif
    for (int i=0;i<TURN;i++) assert(sine(i)==-sine(-i));
    test_sensor();
    test_sunlight();
    test_power_prompt();
    flight_reset();
    assert(!flight_draw(NULL,480,0,0,240,240));
    assert(!flight_draw(image,479,0,0,240,240));
    assert(!flight_draw(image,480,-1,0,240,240));
    assert(!flight_draw(image,480,0,225,240,16));
    int prev=-20;
    bool lock=false,launched=false,evaded=false,flares=false;
    if (mode==4 || mode==7) {
        for (int i=0;i<FOES;i++) sim.enemy[i].wait=100;
        sim.has_imu=true;
    }
    for(int n=0;n<count;n++) {
        int ms=n*step;
        if (mode==4) {
            /* Isolate the six joints with identical aircraft and camera matrices. */
            int demand=mul(sine(n*256),256);
            sim.stick_x=n<64?demand:0;
            sim.stick_y=n>=64 && n<128?demand:0;
            sim.stick_z=n>=128?demand:0;
            ms=0;
        }
        if (mode==7) {
            /* Close-range geometry check. Rotate both rigid instances in
             * front of the actual chase lens, leaving the Su-27 in place. */
            for (int i=0;i<2;i++) {
                int side=is_f15(i)?-1:1;
                foe_t *a=&sim.enemy[i];
                a->wait=0;
                vec_t centre={side*10*M,7*M,32*M};
                a->p=world(sim.cam,sub(centre,sim.offset));
                a->basis=attitude(side*(n*128+930),-670,side*1750);
            }
            ms=0;
        }
        /* Mode 0 replays one frame-start snapshot per MDK callback. The
         * boost edge belongs to that callback and applies to its whole dt. */
        if (mode) {
            for (int t=prev+20;t<ms;t+=20) flight_advance(t,input(t,mode));
        }
        flight_prepare(ms,input(ms,mode));
        prev=ms;
        lock|=sim.danger>0;
        launched|=sim.inbound>0;
        evaded|=sim.evaded>0;
        flares|=sim.diverted!=0;
        if (mode==4) {
            assert(hinge[1].sn==-hinge[2].sn);
            assert(hinge[5].sn==hinge[6].sn);
            if (n>=64) assert(hinge[3].sn==hinge[4].sn);
        }
        assert(!mesh.overflow);
        int total=mesh.start[THD_BANDS];
        for (int k=0;k<FOES;k++) if (opponents[k].face_count) {
            assert(!opponents[k].overflow);
            total+=opponents[k].start[THD_BANDS];
        }
        assert(total<=REFS);
        if (total>peak) peak=total;
        for (int i=0;i<BODY_V;i++) {
            assert(pts[i].z>8000 && pts[i].z<64000);
            assert(pts[i].x>=0 && pts[i].x<W*8 && pts[i].y>0 && pts[i].y<H*8);
        }
        assert(flight_draw(image,2*W,0,0,W,H));
        if (verify) {
            compare(120,16);
            compare(47,23);
            if (n%40==0) {
                mesh.overflow=true;
                for (int k=0;k<FOES;k++) opponents[k].overflow=true;
                compare(113,33);
            }
        }
        if (verify<2) assert(fwrite(image,1,sizeof image,stdout)==sizeof image);
    }
    if (mode==5 && count*step>=8000) assert(lock && launched && evaded && sim.hull==HULL && sim.kills==1);
    if (mode==3) assert(!sim.kills && !sim.remaining && !sim.feed);
    if (count==301 && step==40 && mode==1) assert(sim.kills>=1);
    if (mode==6 && count*step>=3000) assert(flares);
    if (mode==6 && count==191 && step==40) assert(sim.guided_count==2 && sim.kills==1);
    if (!mode && count==40 && step==200) assert(flares && launched && sim.hull==2);
    fprintf(stderr,"%d frames, %d ms, peak refs %d/%d, %d kills, mode %d, verify %d\n",
            count,(count-1)*step,peak,REFS,sim.kills,mode,verify);
    return 0;
}

