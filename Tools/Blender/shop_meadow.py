"""Run after meadow.py and meadow_props.py. Pass -- --town to bake the entire meadow."""
from pathlib import Path
import json, random, math, sys
from collections import defaultdict
import bpy
import numpy as np

out = Path(__file__).resolve().parents[2]/'Saved/Terrain'
fields = dict(np.load(out/'fields.npz'))
original = json.loads((out/'placements.json').read_text())
paved = '--paved' in sys.argv
town = '--town' in sys.argv or paved
prefix = 'Paved' if paved else 'Town' if town else 'Shop'
if paved:
    sys.path.insert(0,str(Path(__file__).resolve().parent))
    from avenue_lanes import lanes
    lanes(out,fields)
size, span = (4096,5120) if town else (2048,1024)
rng = np.random.default_rng(692)
rd = random.Random(692)
clip = lambda a: np.clip(a,0,1)
def smooth(t):
    t = clip(t)
    return t*t*(3-2*t)

def sample(a,x,y):
    u,v = (x+2560)*((len(a)-1)/5120),(y+2560)*((len(a)-1)/5120)
    if np.isscalar(u):
        i,j = int(u),int(v)
    else:
        i,j = u.astype('i'),v.astype('i')
    s,t = u-i,v-j
    return (a[j,i]*(1-s)+a[j,i+1]*s)*(1-t)+(a[j+1,i]*(1-s)+a[j+1,i+1]*s)*t

def weight(x,y):
    if town:
        return smooth((sample(fields['coast'],x,y)-21)/25)*smooth((-sample(fields['farm'],x,y)+2)/24)
    # Keep the study clear of water, fields and the clamped UV boundary.
    return (smooth((482-np.abs(x))/115)*smooth((470-np.abs(y))/125)
            *smooth((sample(fields['coast'],x,y)-33)/40)*smooth((-sample(fields['farm'],x,y)-5)/35))

# Keep movable decorations independent of albedo, normals and occlusion.
extra = defaultdict(list)
def place(kind,x,y,scale):
    z = sample(fields['land'],x,y)
    extra[kind].append([round(float(v),3) for v in (x,y,z,rd.uniform(0,360),scale)])

for _ in range(42500 if town else 4650):
    if town:
        x,y = rd.uniform(-1680,1680),rd.uniform(-1680,1680)
        radius = math.hypot(x,y)
        if radius>1600: continue
        if radius>450 and rd.random()>.45 and sample(fields['road'],x,y)>16: continue
    else:
        x,y = rd.uniform(-454,420),rd.uniform(-440,435)
    if rd.random()>weight(x,y): continue
    d = sample(fields['road'],x,y)
    if -15<d<-2 and rd.random()<.46:
        place('Gravel'+str(rd.randrange(3)),x,y,rd.uniform(.44,.94))
    if d<2: continue
    # Loose drifts of short clumps, with slightly higher tufts on the verge.
    near = d<11
    if not near and rd.random()>.28+.16*math.sin(x/22+y/35): continue
    for _ in range(rd.randint(2,5)):
        a,b = x+rd.gauss(0,5),y+rd.gauss(0,5)
        if sample(fields['road'],a,b)>1 and (not town or weight(a,b)>.5):
            place('Grass'+str(rd.randrange(2)),a,b,rd.uniform(.26,.65) if near else rd.uniform(.18,.41))
for key,items in original.items():
    if not key.startswith(('Bloom','Boulder')): continue
    for x,y,z,yaw,sc in items:
        if max(abs(x),abs(y))>(1590 if town else 400) or weight(x,y)<.5: continue
        for i in range(3):
            a,b = x+rd.gauss(0,9),y+rd.gauss(0,9)
            if sample(fields['road'],a,b)<7: continue
            if town and weight(a,b)<.5: continue
            kind = ('Bloom'+str(rd.randrange(2))) if i==0 else 'Grass2'
            place(kind,a,b,rd.uniform(.67,1.17))
(out/(prefix+'Scatter.json')).write_text(json.dumps(extra))
print(prefix+' scatter', {k:len(v) for k,v in extra.items()},flush=True)

def save(name,data):
    image = bpy.data.images.new(name,size,size,alpha=False,float_buffer=False)
    pixels = np.ones((size,size,4),'f')
    pixels[:,:,:3] = clip(data[::-1])
    image.pixels.foreach_set(pixels.ravel())
    image.filepath_raw = str(out/(prefix+name+'.png'))
    image.file_format = 'PNG'
    image.save()
    bpy.data.images.remove(image)
    print('Saved',name,flush=True)

# Fields in centimetres. Generate in strips to bound memory use.
grids = [rng.standard_normal((n,n),dtype='f') for n in (31,63,129,257,512,1024,1536)]
if town:
    # Extend the seeded study outwards without tiling it. Leave headroom for warped coordinates.
    for k,center in enumerate(grids):
        n = len(center)
        grid = rng.standard_normal((3*n+2,5*n+2),dtype='f')
        grid[n:2*n,2*n:3*n] = center
        grids[k] = grid
def noise(k,x,y):
    g = grids[k]
    if town:
        n = (len(g)-2)//3
        u,v = (x+4500)*n/1800,(y+2700)*n/1800
    else:
        u,v = (x+900)*len(g)/1800,(y+900)*len(g)/1800
    i,j = u.astype('i'),v.astype('i')
    s,t = smooth(u-i),smooth(v-j)
    return (g[j,i]*(1-s)+g[j,i+1]*s)*(1-t)+(g[j+1,i]*(1-s)+g[j+1,i+1]*s)*t

base = np.empty((size,size,3),'f')
masks = np.empty_like(base)
height = np.empty((size,size),'f')
axis = (np.arange(size,dtype='f')+.5-size/2)*(span/size)
x = axis[None,:]
for start in range(0,size,128):
    region = slice(start,start+128)
    y = axis[region,None]
    w = weight(x,y)
    broad = noise(0,x,y)
    patch = noise(1,x,y)
    tuft = noise(2,x,y)
    clump = noise(3,x,y)
    grain = noise(5,x,y)
    grit = noise(6,x,y)
    # Short directional marks: coherent at clump scale, changing angle across the lawn.
    u = x-.37*y+2.9*tuft+.96*clump
    v = .42*y+1.18*patch+.27*grain
    fiber = noise(6,u,v)
    ridge = noise(5,u+.64,v)
    blades = .46*fiber+.26*ridge+.17*clump+.11*grain
    d = sample(fields['road'],x,y)+1.75*tuft+1.6*clump+3.2*blades+.73*grit
    if paved:
        d+=1.25*patch
        # Override the previous base colour at the new field entrances only.
        w=np.maximum(w,smooth((9-d)/10)*smooth((sample(fields['coast'],x,y)-9)/18))
        contact=sample(fields['contact'],x,y)
    lawn = smooth((d+2.6)/5.5)
    rim = np.exp(-np.square((d+1)/6.0))
    warm = smooth(.52+.23*broad+.175*patch+.105*tuft)
    value = np.maximum(.33,1+.10*broad+.081*patch+.067*tuft+.073*clump+.49*blades+.047*grit)
    dust = (1+.037*patch+.038*tuft+.052*clump+.077*grain+.071*grit)*(.74+.26*smooth(-d/22))
    if paved:
        dust*=1-.29*contact
        dust*=1+.038*ridge+.024*fiber
    for ch,(dark,gold,soil) in enumerate(zip((.067,.164,.006),(.175,.237,.008),(.62,.315,.119))):
        grass = (dark+(gold-dark)*warm)*value
        linear = (grass*lawn+soil*dust*(1-lawn))*(1-.16*rim)
        base[region,:,ch] = 1.055*clip(linear)**(1/2.4)-.055
    height[region] = w*((.38*tuft+.27*clump+.53*blades+.08*grit+.78)*lawn+
                        (.072*clump+.054*grain+.048*grit)*(1-lawn))
    masks[region,:,0] = 1-w*(.13*rim+.16*clip(.55-blades)*lawn)
    if paved: masks[region,:,0]*=1-.18*contact
    masks[region,:,1] = .90+w*(-.10+.10*lawn+.042*grain)
    masks[region,:,2] = w
save('Pigment',base)
save('Surface',masks)
del base, masks, grids
dy,dx = np.gradient(height,span/size)
normal = np.stack((-dx,-dy,np.ones_like(dx)),axis=-1)
normal /= np.linalg.norm(normal,axis=-1,keepdims=True)
save('Relief',normal*.5+.5)
