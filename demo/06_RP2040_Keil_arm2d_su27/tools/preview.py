"""Encode the C renderer's RGB565 replay. No scene elements are drawn here."""
from pathlib import Path
import argparse
import subprocess
import sys
import numpy as np
from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
OUT = ROOT/'preview'
EXE = ROOT/'build'/('host.exe' if sys.platform=='win32' else 'host')

def frames(n,step,mode,verify=0):
    data=subprocess.check_output([str(EXE),str(n),str(step),str(mode),str(verify)])
    a=np.frombuffer(data,dtype='<u2').reshape(n,240,240)
    rgb=np.stack(((a>>11)*255//31,((a>>5)&63)*255//63,(a&31)*255//31),axis=-1)
    return [Image.fromarray(x) for x in rgb.astype('uint8')]

def contact(images,nx,scale=1):
    im=Image.new('RGB',(nx*240,((len(images)+nx-1)//nx)*240))
    for i,f in enumerate(images):
        im.paste(f,(i%nx*240,i//nx*240))
    return im.resize((im.width*scale,im.height*scale),Image.Resampling.NEAREST)

def movie(seq,name,pal):
    out=[f.quantize(palette=pal,dither=Image.Dither.NONE) for f in seq]
    out[0].save(OUT/(name+'.gif'),save_all=True,append_images=out[1:],
                duration=40,loop=0,disposal=1,optimize=False)

if __name__=='__main__':
    ap=argparse.ArgumentParser()
    ap.add_argument('--quick',action='store_true')
    ap.add_argument('--sunlight',action='store_true',help='render only the six-second turn past the sun')
    ap.add_argument('--exe',type=Path,default=EXE,help='use a separately built host renderer')
    args=ap.parse_args()
    EXE=args.exe.resolve()
    OUT.mkdir(exist_ok=True)
    if args.sunlight:
        turn=frames(150,40,8,int(not args.quick))
        contact([turn[i] for i in (30,55,68,77,91,104)],3,2).save(OUT/'sunlight.png')
        if not args.quick:
            sample=contact(turn[::6],5)
            movie(turn,'sunlight',sample.quantize(256,method=Image.Quantize.MEDIANCUT))
        sys.exit(0)
    data=frames(301,40,1,int(not args.quick))
    contact([data[i] for i in (0,14,30,41,57,71,89,106,120,133,170,200,217,235,250,280)],4).save(OUT/'maneuvers.png')
    contact([data[14],data[70],data[107],data[132]],2,2).save(OUT/'detail.png')
    data[14].resize((720,720),Image.Resampling.NEAREST).save(OUT/'su27.png')
    contact(frames(40,200,0,1),5).save(OUT/'reference.png')
    fight=frames(211,40,5,int(not args.quick))
    contact([fight[i] for i in (14,30,61,92,113,132,150,161)],4).save(OUT/'engagement.png')
    contact([fight[i] for i in (13,31,111,136)],2,2).save(OUT/'combat.png')
    close=frames(128,40,7,int(not args.quick))
    contact([close[i] for i in (1,20,41,58)],2,2).save(OUT/'fighters.png')
    decoys=frames(191,40,6,int(not args.quick))
    contact([decoys[i] for i in (51,61,67,73)],2,2).save(OUT/'flares.png')
    damage=frames(381,40,3,int(not args.quick))
    contact([damage[i] for i in (169,176,343,351)],2,2).save(OUT/'damage.png')
    if not args.quick:
        # Show actual hinge movement with an unchanging chase camera.
        axes=frames(192,40,4,1)
        crops=[a.crop((35,120,205,203)).resize((510,249),Image.Resampling.NEAREST) for a in axes]
        fixed=contact(axes[::16],4).quantize(256,method=Image.Quantize.MEDIANCUT)
        crops=[f.quantize(palette=fixed,dither=Image.Dither.NONE) for f in crops]
        crops[0].save(OUT/'surfaces.gif',save_all=True,append_images=crops[1:],
                      duration=40,loop=0,disposal=1,optimize=False)
        sample=contact(data[::12]+fight[::10]+close[::8]+decoys[::10]+damage[170:198:3]+damage[338:367:3],6)
        # Reserve a few entries for small markers and lights lost by area weighting.
        pal=sample.quantize(240,method=Image.Quantize.MEDIANCUT)
        fixed565=[0x10e4,0xb716,0xef7c,0xf269,0xfecd,0xe79b,0x87b3,0xfff4,
                  0xff2f,0xfe0a,0xebc7,0xbd13,0xc1c7,0xe443,0xb266,0x4ef5]
        entries=pal.getpalette()[:240*3]
        for c in fixed565:
            entries.extend([(c>>11)*255//31,((c>>5)&63)*255//63,(c&31)*255//31])
        pal.putpalette(entries)
        for seq,name in [(data,'intercept'),(fight,'counterattack'),
                         (decoys[34:],'flares'),(close,'fighters'),
                         (damage[125:206]+damage[304:],'damage')]:
            movie(seq,name,pal)
