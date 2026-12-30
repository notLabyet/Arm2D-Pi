"""Bake a tileable archipelago, two filtered distance levels and a sky panorama.
These are textures for perspective sampling. All pixels are synthesized here."""
from pathlib import Path
import math
import numpy as np
from scipy.ndimage import gaussian_filter, map_coordinates
from PIL import Image

ROOT=Path(__file__).resolve().parents[1]
rng=np.random.default_rng(327)
def sat(x): return np.clip(x,0,1)
def blend(a,b,m):
    return np.asarray(a)+(np.asarray(b)-np.asarray(a))*sat(m)[...,None]
def noise(shape,ry,rx=None):
    if rx is None: rx=ry
    h,w=shape
    g=rng.normal(size=(max(3,round(h/ry)),max(3,round(w/rx))))
    yy,xx=np.indices(shape,dtype=float)
    return map_coordinates(g,[yy*g.shape[0]/h,xx*g.shape[1]/w],order=3,mode='grid-wrap')
def fbm(shape,r,decay=.56,stretch=1,n=6):
    return sum(noise(shape,r/(2**i),r*stretch/(2**i))*decay**i for i in range(n))

def sky():
    shape=(320,2048)
    y,x=np.indices(shape)
    dx=(x+1024-106)%2048-1024
    dist=np.hypot(dx,y-92)
    glow=np.exp(-dist/75)
    img=blend([215,215,204],[106,142,173],1-np.exp(-y/45))
    img=blend(img,[36,66,102],1-np.exp(-y/153))
    img+=glow[...,None]*[82,69,54]
    # Wind-sheared veils of cirrus in the upper sky.
    veil=fbm(shape,8,.61,8,4)*.085+noise(shape,36,98)*.09
    img=blend(img,[228,229,222],(.07+veil)*sat(y/80))
    for low,high,size,phase in [(8,25,14,190),(11,67,33,23),(30,147,49,114)]:
        # Height fields modulate billows along a seamless azimuth.
        weather=fbm((8,2048),69,.46,1,4)[0,:]
        cloud=fbm(shape,size,.54,1.22,6)
        top=high+weather*size*.6
        cloud+=weather*.26+.3*np.cos((x-phase)*math.tau/256)
        cloud-=np.maximum(y-top,0)/(size*.35)
        cloud-=np.maximum(low-y,0)/(size*.11)
        cloud-=(y-low)/float(high)*.55
        if size>20: cloud-=.47*sat((132-np.abs((x+1024)%2048-1024))/55)
        density=sat((cloud-(.26 if size<40 else 1.01))*1.05)*sat((y-low+6)/6)
        if size>40: density*=sat((np.abs((x+1024)%2048-1024)-50)/70)
        light=1-gaussian_filter(np.roll(density,(-6,-3),(0,1)),(3,4),mode='wrap')
        shadow=blend([100,118,140],[209,210,205],.15+light*.71+glow*.48)
        cloudcolor=blend(shadow,[247,243,232],light*1.09+sat((y-low)/(high-low))*.26)
        img=blend(img,cloudcolor,density*(.63 if size<20 else .86))
    img=blend(img,[247,226,196],np.exp(-(dist/49)**2)*.48)
    img=blend(img,[255,247,230],np.exp(-(dist/19)**2)*.90)
    img[dist<8]=[255,255,250]
    # Distant island ridges at the horizon with progressive aerial haze.
    for i,c in enumerate(([164,175,183],[144,158,172],[121,137,151])):
        h=fbm((8,2048),42,.58,1.3,6)[0]*[7,5,3][i]+[9,4,0][i]
        h=gaussian_filter(h,.74,mode='wrap')
        ridge=np.broadcast_to(c,img.shape)+glow[...,None]*[18,14,11]
        img=blend(img,ridge,(h-y+1)*.76)
    img=blend(img,[174,184,188],np.exp(-y/7)*.36)
    return np.clip(img,0,255).astype('uint8')

def terrain():
    shape=(1024,1024)
    z,x=np.indices(shape)
    height=fbm(shape,76,.53,n=7)*.22+noise(shape,163)*.33-.40
    for u,v,a,b,amount in [(405,259,65,110,.91),(600,350,68,49,.76),
                            (516,167,62,100,-.77),(628,193,34,42,.49),
                            (484,457,78,52,.62),(552,549,21,36,.51)]:
        height+=np.exp(-((x-u)/a)**2-((z-v)/b)**2)*amount
    # Small islands, varying shallow-water colour, broken sunlit wave crests.
    hi=noise(shape,2)
    surf=fbm(shape,8,.54,2.6,4)
    deep=blend([28,50,69],[68,97,112],.42+surf*.16+noise(shape,105)*.19)
    shelf=np.exp(np.minimum(0,height+.06)*7)
    deep=blend(deep,[65,108,114],shelf*.59)
    deep=blend(deep,[107,141,139],(height+.095)*7.7+hi*.046)
    foamy=sat(1-abs(height+.012)*50)
    deep=blend(deep,[190,197,188],foamy*.48)
    deep=blend(deep,[179,199,208],sat((noise(shape,1.2,3)-1.52)*.95)*.27)
    # Layered terrain normals and cast relief shadows baked into the map.
    h=np.maximum(0,height)
    dz,dx=np.gradient(gaussian_filter(h,.84,mode='wrap'))
    lighting=(dx*-.67-dz*.74)*32+noise(shape,2)*.24
    land=blend([36,57,61],[128,137,102],.50+lighting*.44)
    land=blend(land,[160,156,134],(h-.41)*1.3+lighting*.23)
    land=blend(land,[181,169,140],(1-h*26)*.81)
    img=blend(deep,land,20*height+.52)
    # A headland with an airfield and adjacent blocks, seen off the left wing.
    u=x-425+.29*(z-244)
    v=z-244-.29*(x-425)
    city=(abs(u+20)<17)&(abs(v)<43)&(height>.026)
    buildings=blend([76,103,108],[198,205,190],rng.random(shape))
    buildings[(np.floor(u)%7<1)|(np.floor(v)%9<1)]=[70,87,89]
    img[city]=buildings[city]
    pad=(abs(u)<5)&(abs(v)<62)
    img[pad]=[148,158,115]
    img[pad&(abs(u)<3)]=[90,103,107]
    img[pad&(abs(u)<.61)&(np.floor(v)%5<3)]=[225,230,207]
    img[pad&(abs(u)<3)&(abs(v)>54)&(abs(v)<58)]=[223,229,212]
    # Broken cloud shadows move over the scene by parallax as the jet flies.
    shade=gaussian_filter(sat((fbm(shape,56,.54,n=5)-.9)*3),2.3,mode='wrap')
    img=blend(img,[21,41,64],shade*.31)
    return np.clip(img,0,255).astype('uint8')

def rgb565(p):
    p=np.clip(p,0,255).astype(np.uint16)
    return ((p[...,0]>>3)<<11)|((p[...,1]>>2)<<5)|(p[...,2]>>3)
def export(f,name,data,typ='uint8_t'):
    a=np.asarray(data)
    dims=''.join(f'[{n}]' for n in a.shape)
    print(f'static const {typ} {name}{dims}={{',file=f)
    for row in a.reshape(-1,a.shape[-1]):
        if a.ndim>1: print('{',end='',file=f)
        for i in range(0,len(row),48):
            print(','.join(map(str,row[i:i+48]))+',',file=f)
        if a.ndim>1: print('},',file=f)
    print('};',file=f)

def quant(img):
    im=Image.fromarray(img).quantize(colors=256,dither=Image.Dither.NONE)
    return im,np.array(im.getpalette()).reshape(256,3)
if __name__=='__main__':
    s=sky()
    a=terrain()
    sky_img,sky_pal=quant(s)
    sea_img,sea_pal=quant(a)
    with (ROOT/'3d'/'flight_sky.inc').open('w',newline='\n') as f:
        print('/* Generated from periodic noise by tools/sky.py */',file=f)
        export(f,'sky_ramp',rgb565(sky_pal),'uint16_t')
        export(f,'sea_ramp',[rgb565(blend(sea_pal,[163,175,182],np.array((i/31)**1.65*.96)))
              for i in range(32)],'uint16_t')
        # Sun glitter picks up exposed wave crests. Keep land out of the reflection.
        r,g,b=sea_pal.T
        spec=sat((b-r-18)/18)*sat((b-g+7)/17)*sat((g-39)/65)**2
        export(f,'spec_strength',np.round(spec*21).astype('uint8'))
        export(f,'atan_lut',[round(math.atan(i/512)*2048*16/math.tau) for i in range(513)],'uint16_t')
        export(f,'sky_tex',np.asarray(sky_img))
        export(f,'land_tex',np.asarray(sea_img).ravel())
        for n in (256,64):
            small=Image.fromarray(a).resize((n,n),Image.Resampling.BOX)
            export(f,f'land_{n}',np.asarray(small.quantize(palette=sea_img,dither=Image.Dither.NONE)).ravel())
    print('Wrote sky, sea and island textures.')
