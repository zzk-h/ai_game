"""Build a small reusable set of static garden models in centimetres."""
import bpy
import json
import math
import random
from pathlib import Path
from math import sin, cos, pi
import numpy as np

root = Path(__file__).resolve().parents[2]
out = root/'Saved/Terrain/Garden'
out.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
rng = random.Random(8822)
rnd = rng.uniform
tau = 2*pi
# The same UV atlas carries leaf gradients, petal edges, stone flecks and cut wood.
ramps = [
    ('3D5819','A8C43D'), ('4D6C1C','D6D957'), ('3B6121','8AB734'), ('5C7421','B5D348'),
    ('163C26','33834D'), ('185032','50A760'), ('103E2E','3C935B'), ('286238','71B657'),
    ('534236','AA774B'), ('675B4C','CFB99B'), ('5B574C','B0A993'), ('685644','E0C6A3'),
    ('F7C05B','FFFFF5'), ('DF740B','FFE639'), ('AC500C','FFBB14'), ('553322','C98142'),
    ('A46028','F1B85F'), ('663E27','C58B47'), ('891D16','FC5130'), ('466C12','BBDA3B'),
    ('8D4F14','FFCB49'), ('C58D36','FFF5A1'), ('302B30','6A6560'), ('4C5058','B2B1AC'),
    ('785C32','C39C58'), ('5F6523','99B040'), ('88672D','FF8423'), ('684B30','D89845'),
]
n = 1024
data = np.ones((n,n,4),'f')
seed = np.random.default_rng(321)
for i,(lo,hi) in enumerate(ramps):
    col,row = i%8,i//8
    tile = data[128*row:128*row+128,128*col:128*col+128,:3]
    def rgb(h): return np.array([int(h[a:a+2],16) for a in (0,2,4)])/255
    t = np.clip((np.arange(128)[:,None,None]-10)/108,0,1)
    tile[:] = rgb(lo)*(1-t)+rgb(hi)*t
    if i in (9,10,11):
        tile += seed.normal(0,.032,(128,128,1))+seed.normal(0,.022,(16,16,1)).repeat(8,0).repeat(8,1)
    if i in (8,15,16,17,27): tile += seed.normal(0,.027,(1,128,1))
tex = bpy.data.images.new('GardenPigments',n,n,alpha=False)
tex.pixels.foreach_set(np.clip(data,0,1).ravel())
tex.filepath_raw = str(out/'GardenPigments.png')
tex.file_format = 'PNG'
tex.save()
tex.pack()
mat = bpy.data.materials.new('GardenPigments')
mat.use_nodes = True
tree = mat.node_tree
img = tree.nodes.new('ShaderNodeTexImage')
img.image = tex
tree.links.new(img.outputs['Color'],tree.nodes['Principled BSDF'].inputs['Base Color'])
tree.nodes['Principled BSDF'].inputs['Roughness'].default_value = .83

verts,faces,uvs,smooth,models = [],[],[],[],[]
def face(points,color,light=.65,soft=False):
    if isinstance(light,(int,float)): light = [light]*len(points)
    ids = []
    for (x,y,z),t in zip(points,light):
        ids.append(len(verts))
        verts.append((.01*x,.01*y,.01*z))
        uvs.append(((color%8+.5+.37*sin(.12*x+.17*y+.05*z))/8,
                    (color//8+.09+.82*max(0,min(1,t)))/8))
    faces.append(ids)
    smooth.append(soft)

def export(name):
    me = bpy.data.meshes.new(name)
    me.from_pydata(verts,[],faces)
    me.update()
    me.uv_layers.new(name='Pigment').data.foreach_set('uv',np.asarray(uvs,'f').ravel())
    me.polygons.foreach_set('use_smooth',np.asarray(smooth,bool))
    me.materials.append(mat)
    ob = bpy.data.objects.new(name,me)
    bpy.context.collection.objects.link(ob)
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    if any(smooth):
        import bmesh
        bm = bmesh.new()
        bm.from_mesh(me)
        bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.000003)
        bm.to_mesh(me)
        bm.free()
        me.update()
    bpy.ops.export_scene.gltf(filepath=str(out/(name+'.glb')),export_format='GLB',use_selection=True,
        export_yup=True,export_materials='NONE',export_texcoords=True,export_normals=True)
    models.append(name)
    ob.location=((len(models)-1)%5*1.12,(len(models)-1)//5*1.08,0)
    verts.clear(); faces.clear(); uvs.clear(); smooth.clear()

def lathe(x,y,z,r,h,color,profile,sides=10,ellipse=1,soft=False,jitter=0,angle=0):
    outline = [rnd(1-jitter,1+jitter) for i in range(sides)]
    tall = [rnd(-jitter,jitter) for i in range(sides)]
    for j,(elev,w,t) in enumerate(profile):
        ring = []
        for i in range(sides):
            a = tau*i/sides+angle
            f = w*r*outline[i]
            ring.append((x+cos(a)*f,y+sin(a)*f*ellipse,z+h*(elev+tall[i]*w*.48)))
        if j==0: face(ring[::-1],color,t)
        else:
            for i in range(sides):
                q = rnd(-.055,.055) if jitter and not soft else 0
                face([last[i-1],last[i],ring[i],ring[i-1]],color,[v+q,v+q,t+q,t+q],soft)
        last,v = ring,t
    face(ring,color,t)

def leaf(x,y,z,a,l,h,w,color):
    def p(t,s,rise):
        return (x+l*t*cos(a)-s*sin(a), y+l*t*sin(a)+s*cos(a),z+h*rise)
    rootp = p(0,0,0)
    tip = p(1,0,1)
    mid = p(.42,0,.84)
    for d in (-1,1):
        side = p(.43,d*w,.70)
        face([rootp,mid,side] if d==1 else [rootp,side,mid],color,[.02,.69,.41] if d==1 else [.02,.41,.69])
        face([side,mid,tip] if d==1 else [mid,side,tip],color,[.42,.73,1.] if d==1 else [.73,.42,1.])

def clump(x,y,r,leaves,wide):
    for j in range(leaves):
        a = j*2.4+rnd(-.35,.35)
        d = rnd(0,2.6)*r
        leaf(x+cos(a)*d,y+sin(a)*d,-.4,a,r*rnd(4,8) if wide else r*rnd(2,5),
             r*rnd(3,8.5),r*(rnd(1.6,2.8) if wide else rnd(.44,1.17)),rng.randrange(4))
for k in range(3):
    clump(0,0,1.03,[11,14,16][k],k==2)
    export('Herb'+str(k))

def daisy(x,y,z,s,k):
    lathe(x,y,0,.22,z,2,[(0,1,0),(1,.74,.8)],4)
    for j in range(7 if k==0 else 5):
        a = tau*j/(7 if k==0 else 5)
        def pt(t,w,h):return (x+s*(t*cos(a)-w*sin(a)),y+s*(t*sin(a)+w*cos(a)),z+s*h)
        width = .78 if k==0 else 1.
        face([pt(.32,0,.07),pt(1.5,-width,.25),pt(2.38,-width*.6,.57),pt(2.45,width*.5,.63),pt(1.45,width,.32)],
             12+k,[.31,.89,1.,1.,.87])
    lathe(x,y,z,.85*s,.68*s,14,[(0,1,.52),(.74,.91,.9),(1,.54,1)],6)
for k in range(2):
    clump(0,0,.87,12,True)
    for j in range(5):
        a,d = j*2.4,1 if j==0 else rnd(4.7,7.3)
        daisy(cos(a)*d,sin(a)*d,rnd(7.6,12.9),rnd(.93,1.29),k)
    export('Petals'+str(k))

def pine(x,y,h,k):
    lathe(x,y,-2,h*.074,h*.41,8,[(0,1.32,.03),(.28,.91,.5),(1,.6,.7)],8)
    for j,(b,r,l) in enumerate([(.13,.322,.49),(.37,.261,.47),(.595,.193,.405)]):
        lathe(x,y,h*b,h*r,h*l,[[4,5,5],[6,4,7],[4,6,5]][k][j],
              [(0,.81,.03),(.038,.965,.17),(.12,1,.39),(.29,.87,.60),(.73,.40,.83),(.96,.11,.97),(1,.029,1.)],
              12,soft=True,jitter=.024,angle=.35*j)
for k in range(3):
    pine(0,0,100,k)
    export('Fir'+str(k))

for k in range(3):
    lathe(0,0,-1,14,[15,10,12][k],9+k,
        [(0,.79,.11),(.24,1,.38),(.72,.89,.65),(.94,.65,.86),(1,.41,.91)],
        9,ellipse=.84,soft=False,jitter=.164,angle=k)
    export('Crag'+str(k))
for k in range(3):
    for j in range(4):
        lathe(rnd(-7,7),rnd(-4,4),-.3,rnd(1.1,2.7),rnd(.95,1.82),9+(k+j)%3,
              [(0,.83,.25),(.6,1,.63),(1,.49,.92)],6,jitter=.13)
    export('Chips'+str(k))

# Small shop hamper with wicker rim, apples, pears, and leaf greens.
lathe(0,0,0,13,12,17,[(0,.72,.24),(.14,.8,.48),(.89,.99,.66),(1,1,.31)],16,.78)
for i in range(5):
    lathe(0,0,1+i*2.5,10.6+.74*i,1.4,16,[(0,.95,.41),(.56,1,.94),(1,.96,.59)],16,.78)
for i in range(13):
    a = 2.4*i
    r = 8.6*math.sqrt(i/12)
    x,y = cos(a)*r,sin(a)*r*.76
    z = 13.8-r*.29
    lathe(x,y,z,2.83,5.6,[18,19,26,18][i%4],[(0,.55,.35),(.4,1,.73),(.75,.9,.92),(1,.41,.89)],8,soft=True)
    leaf(x,y,z+5,a,2.8,1.3,1,2)
export('Produce')

# A tied sheaf with uneven ears.
lathe(0,0,0,10,29,20,[(0,1,.57),(.12,.92,.91),(.42,.54,.65),(.9,.86,1),(1,.81,.75)],13,jitter=.06)
for z in (11,13):
    lathe(0,0,z,6.6,1.9,17,[(0,.94,.33),(.5,1,.73),(1,.97,.42)],12)
for i in range(26):
    a = i*2.4
    d = rnd(1,10)
    x,y = cos(a)*d,sin(a)*d
    lathe(x,y,rnd(23,27),rnd(1.1,2.2),rnd(7,12),20+i%2,[(0,.63,.41),(.63,1,.85),(1,.18,1)],5)
export('Sheaf')

# Forged anvil mounted on a banded oak block.
lathe(0,0,0,13,13,8,[(0,1,.28),(.8,.93,.71),(1,.88,.95)],10,jitter=.035)
lathe(0,0,7,13,2,22,[(0,1,.46),(1,1,.84)],10)
lathe(0,0,13,14,14,22,[(0,1,.48),(.19,.94,.76),(.48,.5,.37),(.84,.9,.69),(1,1,.83)],4,.86,angle=pi/4)
lathe(0,0,25,20,5,23,[(0,.91,.28),(.12,1,.47),(.88,1,.73),(1,.93,.91)],4,.47,angle=pi/4)
for i in range(8):
    def horn(a): return (13,5*cos(a),27+3*sin(a))
    face([horn(i*tau/8),horn((i+1)*tau/8),(27,0,29)],23,[.33,.46,.97])
export('Anvil')
(out/'models.json').write_text(json.dumps(models))
bpy.ops.wm.save_as_mainfile(filepath=str(out/'Garden.blend'))
print('GARDEN exported',models,flush=True)
