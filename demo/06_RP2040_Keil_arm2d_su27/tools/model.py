"""Build the original Su-27 and the F-15 and F-16 directly as indexed meshes.
Units are metres, with the nose pointing along +Z. No downloaded models."""
import math
from pathlib import Path

OUT = Path(__file__).resolve().parents[1]/'3d'/'flight_model.inc'
# Base paint, including the pale blue and darker maritime camouflage panels.
paint = dict(
    ice='b9c3c7', blue='879caa', ocean='576e83', slate='394856', belly='475664',
    deep='232e38', steel='67717b', nozzle='3d434a', rim='99a3aa', hole='151921',
    radome='d4d4ce', white='e3e4df', star='b73735', beacon='ec542e', port='4ddbaf',
    window='1a2732', tint='365e70', glint='95bece', gold='d8b685', heat='e88548',
    foe='333d47', shadow='17212d', edge='6f7780', stripe='d07243', black='101820')
materials = list(paint)
def color(r,g,b):
    r,g,b=(min(255,max(0,round(c))) for c in (r,g,b))
    return ((r>>3)<<11)|((g>>2)<<5)|(b>>3)

def ramp(name, rgb):
    base=bytes.fromhex(rgb)
    values=[]
    for j in range(32):
        gain=.48+j*.020
        if name in ('heat','beacon','port','glint','gold'):
            gain=1
        elif name in ('foe','shadow','stripe','edge','black'):
            gain=.78+j*.012
        values.append(color(*(c*gain+max(0,j-24)*w for c,w in zip(base,(1.7,1.5,1.4)))))
    return values

verts={}
faces=[]
def vertex(p,joint,n):
    size=math.sqrt(sum(a*a for a in n))
    v=tuple(round(c*64) for c in p)+(joint,)+tuple(round(c*100/size) for c in n)
    return verts.setdefault(v,len(verts))

def poly(col,pts,joint=0,n=(0,1,0),bias=0):
    ix=[vertex(p,joint,n) for p in pts]
    for a,b in zip(ix[1:],ix[2:]):
        if len({ix[0],a,b})==3:
            faces.append((ix[0],a,b,materials.index(col),bias))

def tube(stations,cols,sides=10,centre=0,arc=False):
    # station = z, height, half width, half height
    normals=[(math.sin(i*math.pi*2/sides),math.cos(i*math.pi*2/sides),0)
             for i in range(sides)]
    if arc:
        normals=[(math.sin(i*math.pi/sides-math.pi/2),math.cos(i*math.pi/sides-math.pi/2),0)
                 for i in range(sides+1)]
    rings=[[vertex((centre+x*w,y+h*ny,z),0,(x,ny,0))
            for x,ny,_ in normals] for z,y,w,h in stations]
    for k,(r,t) in enumerate(zip(rings,rings[1:])):
        for i in range(sides):
            j=(i+1)%len(normals)
            name=cols[k]
            if isinstance(name,list): name=name[i%len(name)]
            for a,b,c in ((r[i],r[j],t[j]),(r[i],t[j],t[i])):
                if len({a,b,c})==3:
                    faces.append((a,b,c,materials.index(name),0))

def strip(col,p,q,width,fun,joint=0,bias=22):
    x,y=p
    a,b=q
    r=width*.5/math.hypot(a-x,b-y)
    u,v=(b-y)*r,(x-a)*r
    poly(col,[fun(x+u,y+v),fun(a+u,b+v),fun(a-u,b-v),fun(x-u,y-v)],joint,bias=bias)

def red_star(fn,x,y,r,elong):
    for col,k,bias in [('white',1.19,90),('star',1,173)]:
        for i in range(5):
            a=math.tau*i/5
            def pt(d,f):
                return fn(x+math.sin(a+d)*k*r*f,y+math.cos(a+d)*k*r*elong*f)
            poly(col,[fn(x,y),pt(-math.pi/5,.43),pt(0,1),pt(math.pi/5,.43)],bias=bias)

# Forebody, radome, spine and the long tail sting between the exhausts.
tube([(11.86,.02,.01,.01),(10.96,.04,.11,.12),(8.68,.04,.58,.54),
      (7.46,.09,.69,.65),(5.14,.08,.91,.81),(3.1,.0,1.02,.96),
      (1.0,.02,1.06,.84),(-2.75,.07,.95,.68),(-5.4,.06,.74,.5),
      (-6.7,.06,.47,.34),(-8.12,.11,.34,.27),(-9.7,.09,.23,.2),(-10.18,.1,.03,.05)],
     ['steel','radome','ice','blue','blue','ice','blue','ocean','blue','steel','blue','radome'],12)
glass=['window','tint','window','glint','tint','window','window','window']
tube([(7.88,.64,.13,.02),(7.34,.66,.44,.39),(6.4,.68,.65,.98),
      (6.15,.68,.66,1.02),(5.06,.7,.68,1.1),(4.12,.72,.61,.76),
      (3.9,.71,.5,.58),(2.1,.79,.39,.22),(1.07,.81,.2,.02)],
     ['deep','tint','ice',glass,['window','tint','tint','gold','window','window','window','deep'],
      'deep','ocean','blue'],8,arc=True)
for s in (-1,1):
    side=int(s>0)
    def wing(x,z): return (s*x,.25-.038*(x-1.8),z)
    def panel(name,points,j=0,bias=0): poly(name,[wing(*p) for p in points],j,bias=bias)
    # Two-tone leading edge and walkway over the shoulder.
    strip('slate',(.91,4.1),(1.12,1.3),.09,wing,bias=163)
    # LERX into the broad swept wing. Keep the leading slats separate.
    panel('blue',[(.4,7.24),(1.13,5.58),(2.04,1.05),(2.34,-4.24),(.36,-5)])
    panel('ocean',[(1.52,3.45),(1.7,.16),(.72,-1.0),(.83,3.07)],bias=15)
    panel('ice',[(1.55,3.3),(2.04,1.05),(2.12,-1.12),(1.6,-.62)],bias=20)
    panel('blue',[(1.53,1.58),(7.29,-3.59),(7.29,-5.05),(6.8,-5.02),
                  (2.05,-4.16),(1.35,-3.76)])
    panel('ocean',[(1.98,-.22),(3.2,-.11),(4.2,-1.16),(3.65,-1.58),(3.88,-2.48),
                   (2.26,-3.15)],bias=18)
    panel('ice',[(3.66,-2.64),(5.5,-2.22),(6.19,-3.02),(4.96,-3.97),(3.85,-3.5)],bias=19)
    panel('ocean',[(5.86,-3.17),(6.48,-3.07),(7.26,-3.78),(7.27,-4.93),(6.5,-4.88)],
          bias=20)
    panel('ice',[(1.94,1.25),(7.29,-3.59),(7.29,-3.86),(2.05,.88)],bias=35)
    strip('slate',(2.18,.72),(7.12,-3.76),.055,wing,bias=47)
    strip('deep',(2.15,-4.15),(7.23,-5.05),.18,wing,bias=130)
    strip('slate',(4.23,-1.35),(4.27,-4.52),.075,wing,bias=85)
    red_star(wing,5.12,-3.36,.68,1.84)
    # Two flaperon sections share the same hinge per wing.
    joint=1+side
    for i,(a,b,z0,z1) in enumerate([(2.17,4.4,-5.47,-5.36),(4.43,7.18,-5.36,-5.5)]):
        za,zb=-3.81-.17*a,-3.81-.17*b
        panel(('slate','ocean')[i],[(a,za),(b,zb),(b,z1),(a,z0)],joint)
        strip('ice',(a,z0+.06),(b,z1+.06),.13,wing,joint,27)
        strip('slate',(a,z0),(a,za),.07,wing,joint,34)
    # Rails, wingtip stores, underside hardpoints.
    for x,z,w in ((7.27,-3.95,.095),(6.22,-3.8,.107),(4.12,-2.62,.115)):
        y=.035 if x>7 else -.28
        tube([(z+2,y,0,0),(z+1.46,y,w,w),(z+.64,y,w,w),(z+.4,y,w,w),
              (z-1.49,y,w,w),(z-1.52,y,0,0)],['deep','white','star','radome','deep'],5,centre=s*x)
        for d in (-1,1):
            poly('rim',[(s*x,y,z-1.5),(s*(x+d*.31),y,z-1.6),(s*x,y,z-.7)])
        if x>7:
            poly('beacon' if s<0 else 'port',[(s*(x+u),y+.12,z+v)
                                             for u,v in [(-.13,-1.12),(.13,-1.12),(.14,-1.65),(-.12,-1.65)]],bias=32)
    # Fully moving tailplane, pivot just aft of the engine shroud.
    def tail(x,z): return (s*x,.02-.055*(x-1.82),z)
    j=3+side
    for col,pts,b in [
        ('ice',[(1.64,-5.26),(4.89,-7.74),(4.73,-8.68),(2.2,-9.13),(1.59,-8.37)],0),
        ('ocean',[(1.69,-5.61),(4.73,-7.83),(4.61,-8.55),(2.31,-8.97),(1.72,-8.25)],23),
        ('blue',[(2.64,-6.32),(4.73,-7.83),(4.61,-8.55),(4.07,-8.65),(3.86,-7.96),(2.81,-7.45)],51),
        ('slate',[(2.17,-8.99),(4.73,-8.55),(4.73,-8.7),(2.19,-9.17)],70)]:
        poly(col,[tail(*p) for p in pts],j,bias=b*2)
    strip('slate',(2.2,-8.6),(4.65,-8.19),.105,tail,j,155)
    strip('ice',(3.83,-7.16),(4.72,-7.86),.17,tail,j,158)
    strip('ice',(2.76,-6.2),(2.76,-8.96),.09,tail,j,155)
    # Twin nacelles, petal bands, dark rear cavity with a recessed hot ring.
    x=1.19*s
    p=['nozzle','steel']*7
    tube([(2.9,-.28,.58,.42),(.98,-.22,.84,.76),(-2,-.16,.86,.96),
          (-4.5,-.15,.79,.88),(-5.62,-.12,.77,.81),(-6.04,-.14,.76,.78),
          (-6.87,-.17,.76,.75),(-7.06,-.16,.79,.78),(-7.93,-.17,.735,.72),
          (-8.04,-.17,.74,.73),(-8.46,-.17,.69,.69),(-8.47,-.17,.592,.592),
          (-8.31,-.17,.53,.53),(-8.3,-.17,.015,.015)],
         ['belly','blue','ice','ocean','rim','steel','deep',p,'rim',p,'steel','hole','heat'],14,x)
    # An upper service stripe on the nacelle.
    def engine_top(d,z): return (x+d,.76+(z+2)*.035,z)
    for z in (-2.7,-3.16,-3.62,-4.08):
        strip('slate',(-.31,z),(.32,z),.135,engine_top,bias=128)
    # Twin swept fins and trailing rudders. Rearward rake and slightly splayed tips.
    def fin(z,y): return (s*(1.47+.128*y-.036*(z+6)),y,z)
    def patch(name,pts,j=0,b=0):
        poly(name,[fin(*p) for p in pts],j,(s*.94,.12,-.31),b)
    patch('blue',[(-2.05,.53),(-4.46,1.68),(-6.28,3.88),(-7.55,3.88),
                  (-7.25,2.96),(-6.86,.49)])
    patch('ocean',[(-3.05,.55),(-5.62,1.6),(-6.86,1.47),(-6.86,.48)],b=20)
    patch('ice',[(-5.36,2.55),(-6.28,3.88),(-7.55,3.88),(-7.27,2.98),(-6.12,2.61)],b=22)
    patch('star',[(-6.03,3.33),(-6.28,3.88),(-7.55,3.88),(-7.43,3.33)],b=45)
    patch('white',[(-5.75,3.09),(-6.01,3.31),(-7.43,3.31),(-7.34,3.1)],b=49)
    patch('slate',[(-6.8,.47),(-7.2,3.05),(-7.31,3.04),(-6.91,.5)],b=52)
    patch('deep',[(-6.87,.43),(-7.3,3.1),(-7.66,3.05),(-7.94,.44)],5+side)
    patch('blue',[(-7.02,.75),(-7.29,2.84),(-7.6,2.87),(-7.77,.74)],5+side,34)
    patch('ice',[(-7.07,.77),(-7.18,1.3),(-7.73,1.34),(-7.81,.76)],5+side,58)
    # Cap stripes on both faces of the vertical fins.
    patch('star',[(-6.21,3.55),(-6.28,3.87),(-7.57,3.87),(-7.45,3.55)],b=183)
    patch('white',[(-5.99,3.31),(-6.21,3.55),(-7.45,3.55),(-7.37,3.31)],b=192)
    patch('slate',[(-4.43,1.16),(-5.31,1.72),(-7.1,1.47),(-7.01,1.22)],b=151)
    # Give the leading fin edge visible thickness from the chase position.
    for (za,ya),(zb,yb) in zip([(-2,.49),(-4.46,1.68),(-6.28,3.88)],
                              [(-4.46,1.68),(-6.28,3.88),(-7.55,3.88)]):
        a,b=fin(za,ya),fin(zb,yb)
        poly('ice',[a,b,(b[0]-s*.14,b[1],b[2]),(a[0]-s*.14,a[1],a[2])],bias=19)

# Air brake panel, spine stripe, aft dielectric cap.
poly('slate',[(-.58,.9,1.62),(.58,.9,1.62),(.48,.81,-2.41),(-.48,.81,-2.41)],bias=18)
poly('blue',[(-.5,.92,1.54),(.5,.92,1.54),(.41,.83,-2.23),(-.41,.83,-2.23)],bias=46)
for z in (-.32,-.88,-1.44):
    poly('slate',[(-.34,.93,z),(.34,.93,z),(.34,.93,z-.16),(-.34,.93,z-.16)],bias=90)
poly('ice',[(-.14,.85,-1.3),(.14,.85,-1.3),(.11,.51,-5.25),(-.11,.51,-5.25)],bias=47)

main_v,main_f=len(verts),len(faces)
# Standalone, local-index geometry lets both Falcons share their vertices
# and faces. Keep full-detail opponents in flash, accessed only at close range.
from types import SimpleNamespace
from f15 import build_f15
from f16 import build_f16
m = SimpleNamespace(poly=poly,tube=tube,strip=strip,vertex=vertex)
body = (verts,faces)

def distant(twin):
    # At 12-15 pixels across, keep trailing edges and fin thickness readable.
    length,span,tail=(9.65,6.51,8.5) if twin else (7.53,4.99,6.8)
    tube([(length,.02,.01,.01),(length*.51,.21,.65,.72),
          (1,.08,1.48 if twin else 1.06,1.02),
          (-tail+.87,-.06,1.53 if twin else .88,.82),
          (-tail,-.12,1.45 if twin else .82,.78)],
         ['rim','steel','foe','nozzle'],6)
    for side in (-1,1):
        def point(x,y,z): return (x*side,y,z)
        end=-4.1 if twin else -3.14
        front=-2.58 if twin else -1.94
        poly('edge',[point(.3,.15,3.04),point(span,0,front),
                     point(span,0,end),point(.46,.18,end-.21)])
        poly('deep',[point(.46,.18,end-.21),point(span,0,end),
                     point(span,-.26,end),point(.46,-.22,end-.21)])
        poly('foe',[point(.5,0,end),point(.7*span,-.12,-tail+1.05),
                    point(.68*span,-.3,-tail-.34),point(.45,-.06,-tail+.07)])
        x=1.74 if twin else .13
        h=3.64 if twin else 3.26
        poly('foe',[point(x,.01,end+.57),point(x,h,-tail+1.96),
                    point(x,h,-tail+.5),point(x,.04,-tail+.3)])
        a=.17 if twin else .26
        poly('steel',[point(x-a,.04,-tail+.3),point(x+a,.04,-tail+.3),
                      point(x+a*.6,h,-tail+.5),point(x-a*.6,h,-tail+.5)])
    for cx in ((-.89,.89) if twin else (0,)):
        poly('heat',[(cx+.48*math.cos(i*math.tau/6),-.13+.48*math.sin(i*math.tau/6),-tail-.07)
                     for i in range(6)],n=(0,0,-1))

def rows(f,items):
    for item in items:
        print('    {'+','.join(map(str,item))+'},',file=f)

def emit(f,name,vs,fs):
    nv,nf=len(vs),len(fs)
    assert nv and nf and all(0<=i<nv for face in fs for i in face[:3])
    if name!='BODY':
        assert all(v[3]==0 for v in vs)
        assert max(sum(q*q for q in v[:3]) for v in vs)<(12*64)**2
    tag='' if name=='BODY' else name.lower()+'_'
    print(f'enum {{ {name}_V={nv}, {name}_F={nf} }};',file=f)
    print('static const part_vertex_t '+tag+'model[]={',file=f)
    rows(f,vs)
    print('};\nstatic const tri_t '+tag+'tris[]={',file=f)
    rows(f,fs)
    print('};',file=f)
    print(name,nv,'vertices,',nf,'faces')

with OUT.open('w',newline='\n') as f:
    print('/* Generated by tools/model.py */',file=f)
    emit(f,'BODY',*body)
    for name,build in [('F15',build_f15),('F16',build_f16),
                       ('F15_FAR',lambda _:distant(True)), ('F16_FAR',lambda _:distant(False))]:
        verts,faces={},[]
        build(m)
        emit(f,name,verts,faces)
    print('static const uint16_t palette[][THD_RAMP]={',file=f)
    rows(f,[ramp(k,v) for k,v in paint.items()])
    print('};',file=f)
