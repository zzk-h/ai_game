"""Bake a shallow shelf from the original level height field, plus a periodic slope texture."""
from pathlib import Path
import numpy as np, json, random, math
from PIL import Image
from collections import defaultdict
src=Path(__file__).resolve().parents[2]/'Saved/Terrain'
out=src/'Breeze'
out.mkdir(exist_ok=True)
data=np.load(src/'fields.npz')
Z=data['land']
C=data['coast']
r=random.Random(332)
rng=np.random.default_rng(286)
def smooth(a):
    a=np.clip(a,0,1)
    return a*a*(3-2*a)
def sample(m,x,y):
    u=x/26.5+256
    v=y/26.5+256
    i=np.int32(u)
    j=np.int32(v)
    a=u-i
    b=v-j
    return (m[j,i]*(1-a)+m[j,i+1]*a)*(1-b)+(m[j+1,i]*(1-a)+m[j+1,i+1]*a)*b
def noise(size):
    tile=rng.uniform(-1,1,(size,size)).astype('f')
    return np.array(Image.fromarray(tile).resize((2048,1536),Image.Resampling.BICUBIC))
# Give the shallow shelf both optical depth and submerged clusters of rounded pebbles.
xx,yy=np.meshgrid(np.arange(2048,dtype='f')*2-2799,np.arange(1536,dtype='f')*2+601)
coast=sample(C,xx,yy).astype('f')
depth=np.clip((3.5-coast)/96,0,1)
shade=(1+.045*noise(50)+.027*noise(175)+.033*noise(580)+.024*noise(1000))
depth=np.clip(depth+.038*noise(90),0,1)
rgb=np.array([194,183,130],dtype='f')+smooth(depth/.18)[:,:,None]*np.array([-96,-6,29],dtype='f')
rgb+=smooth((depth-.035)/.42)[:,:,None]*np.array([-65,-49,-30],dtype='f')
rgb+=smooth((depth-.32)/.68)[:,:,None]*np.array([-21,-41,-26],dtype='f')
rgb*=shade[:,:,None]
sites=np.column_stack(np.where((depth>.06)&(depth<.47)))
# Subsample the original scatter sequence so the shoreline layout stays deterministic.
for cluster,(y,x) in enumerate(sites[rng.integers(0,len(sites),620)]):
    for _ in range(r.randint(2,6)):
        i=x+r.randint(-13,13)
        j=y+r.randint(-10,10)
        if not 18<i<2030 or not 18<j<1518:continue
        b=r.uniform(1.2,7)
        v,u=np.mgrid[-16:17,-16:17]
        u=u/b
        v=(v+.25*u)/(.74*b)
        size=u*u+v*v
        tile=rgb[j-16:j+17,i-16:i+17]
        tint=np.array([153,171,141])*r.uniform(.76,1.18)
        if cluster>=248 or _>3:continue
        tile*=1-.23*smooth(1.2-(u-.29)**2-(v-.35)**2)[:,:,None]
        m=smooth((1-size)*4)[:,:,None]*.6
        tile[:]=tile*(1-m)+tint*(.88-.20*v-.14*u-.13*size)[:,:,None]*m
Image.fromarray(np.clip(rgb,0,255).astype('uint8')).save(out/'LakeBottom.png')
Image.fromarray(np.clip(depth*255,0,255).astype('uint8')).convert('RGB').save(out/'Shoal.png')
# Periodic slopes from a sum of band-limited, anisotropic wave trains.
y,x=np.mgrid[0:512,0:512]*math.tau/512
water=np.zeros_like(x)
for _ in range(104):
    k=r.randint(4,25)
    water+=np.sin(x*k+y*r.randint(-7,7)+r.uniform(0,math.tau))/k**1.2
a,b=[np.roll(water,1,i)-np.roll(water,-1,i) for i in [1,0]]
slope=np.stack((a/a.std(),b/b.std(),water/water.std()),axis=2)
Image.fromarray(np.clip(128+47*slope,0,255).astype('uint8')).save(out/'Fetch.png')

# Positions are in the expanded avenue's world centimetres. Keep decorations out of navigation.
poses=defaultdict(list)
def put(name,x,y,z,s):
    poses[name].append([round(float(a),3) for a in (x,y,z,r.uniform(-180,180),s)])
def anchors(low,high,gap,limit):
    pool=np.column_stack(np.where((coast>low)&(coast<high)))
    used=[]
    for i in rng.integers(0,len(pool),limit*60):
        v,u=pool[i]
        x,y=u*2-2799,v*2+601
        if any((x-X)**2+(y-Y)**2<gap*gap for X,Y in used): continue
        used.append((x,y))
        if len(used)>=limit:break
    return used
for x,y in anchors(-5,6,110,52):
    for j in range(r.randint(1,4)):
        X,Y=x+r.uniform(-38,38),y+r.uniform(-35,35)
        z=sample(Z,X,Y)
        if z>-.5:continue
        put('BankStone'+str(r.randrange(3)),X,Y,z-1,r.uniform(.43,1.28)*(1 if j==0 else .64))
for x,y in anchors(-12,1,144,50):
    for j in range(r.randint(1,3)):
        X,Y=x+r.uniform(-23,23),y+r.uniform(-25,25)
        z=sample(Z,X,Y)
        if z>-5:continue
        put('Bulrush'+str(r.randrange(2)),X,Y,z-2,r.uniform(.65,1.24))
for x,y in anchors(-70,-16,186,45):
    for j in range(r.randint(1,3)):
        X,Y=x+math.cos(j*2.4)*j*46,y+math.sin(j*2.4)*j*46
        if sample(Z,X,Y)>-25:continue
        put('Lotus' if j==0 and r.random()<.38 else 'Pad',X,Y,-19.25+r.random()*.35,r.uniform(.56,.89) if j else r.uniform(.93,1.28))
(out/'plan.json').write_text(json.dumps(poses))
print({k:len(v) for k,v in poses.items()})
