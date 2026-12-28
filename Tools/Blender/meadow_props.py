"""Create separate reusable miniature props. Requires meadow.py output."""
import bpy, random, json, math
from pathlib import Path
from math import sin,cos,pi,hypot
import numpy as np
from collections import defaultdict

ROOT=Path(__file__).resolve().parents[2]
OUT=ROOT/'Saved/Terrain'
bpy.ops.wm.read_factory_settings(use_empty=True)
random.seed(176)
rnd=random.uniform
pick=random.choice
TAU=2*pi
# Pigments for slate, limestone, meadow, leaf and petals.
colors=['8B7763','AD9B80','C6AC88','DFCAA5','D6C2A1','96876D','CBBB9A','EEE0B7',
        '626149','86876B','A29F80','BAB899','827D69','999075','BDB08F','E8D6B0',
        '3A6217','608320','7B9F29','96B838','AACC3A','C2D554','E0DF64','718E25',
        '22572D','487B2D','709B31','8BB336','FFC22A','FFF1B4','FFF9E4','CC8423',
        'A5692A','C78A38','E5AE42','F2C755','FFD169','FFE99C','478A7E','C3F5DA']
palette=np.ones((512,512,4),'f')
for i,code in enumerate(colors):
    rgb=np.array([int(code[k:k+2],16) for k in [0,2,4]])/255
    r,c=divmod(i,8)
    palette[64*r:64*r+64,64*c:64*c+64,:3]=rgb
tex=bpy.data.images.new('MeadowPalette',512,512,alpha=False,float_buffer=False)
tex.pixels.foreach_set(palette.ravel())
tex.filepath_raw=str(OUT/'MeadowPalette.png')
tex.file_format='PNG'
tex.save()
mat=bpy.data.materials.new('Pigment')
mat.use_nodes=True
tree=mat.node_tree
image=tree.nodes.new('ShaderNodeTexImage')
image.image=tex
image.location=(-460,260)
tree.links.new(image.outputs['Color'],tree.nodes['Principled BSDF'].inputs['Base Color'])
tree.nodes['Principled BSDF'].inputs['Roughness'].default_value=.81
verts=[]; faces=[]; uv=[]
def face(points,color):
    faces.append(tuple(range(len(verts),len(verts)+len(points))))
    verts.extend(tuple(t*.01 for t in p) for p in points)
    uv.extend([((color%8+.5)/8,(color//8+.5)/8)]*len(points))
def save(name):
    m=bpy.data.meshes.new(name)
    m.from_pydata(verts,[],faces)
    m.update()
    m.uv_layers.new(name='UVMap').data.foreach_set('uv',np.array(uv,'f').ravel())
    m.materials.append(mat)
    ob=bpy.data.objects.new(name,m)
    bpy.context.collection.objects.link(ob)
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active=ob
    bpy.ops.export_scene.gltf(filepath=str(OUT/(name+'.glb')),export_format='GLB',use_selection=True,
        export_yup=True,export_materials='NONE',export_texcoords=True,export_normals=True)
    k=len(bpy.context.scene.objects)-1
    ob.location=((k%5)*.55,(k//5)*.52,0)
    verts.clear(); faces.clear(); uv.clear()

def pebble(x,y,z,r,h,color,n=8,paving=False):
    a=rnd(0,TAU)
    outline=[(cos(a+i*TAU/n)*rnd(.82,1.13),sin(a+i*TAU/n)*rnd(.7,.91)) for i in range(n)]
    sections=[(.89,-.6),(1,.52),(.9,.88),(.78,1)] if paving else [(.78,-.37),(1,.25),(.77,.73),(.43,1)]
    for layer,(fac,ht) in enumerate(sections):
        points=[(x+u*r*fac+ht*r*.09,y+v*r*fac,z+h*ht*(rnd(.91,1.07) if not paving else 1)) for u,v in outline]
        if layer:
            for i in range(n):
                face([lower[i-1],lower[i],points[i],points[i-1]],color+layer-1)
        lower=points
    face(points,color+2)

for i in range(3):
    pebble(0,0,0,11,1.6,[0,1,4][i],7+i,True)
    save('Paver'+str(i))
    pebble(0,0,0,14,[15,9,12][i],[8,12,0][i],7+i)
    save('Boulder'+str(i))
    for j in range(4+i):
        pebble(rnd(-9,9),rnd(-5,5),0,rnd(.8,2.8),rnd(.6,1.5),pick([1,4,12]),5)
    save('Gravel'+str(i))
def leaf(x,y,z,a,length,h,w,col):
    u,v=cos(a),sin(a)
    base=(x,y,z)
    mid=(x+length*.29*u,y+length*.29*v,z+h*.7)
    tip=(x+length*u,y+length*v,z+h)
    left=(mid[0]-v*w,mid[1]+u*w,mid[2]-w*.32)
    right=(mid[0]+v*w,mid[1]-u*w,mid[2]-w*.32)
    face([base,mid,left],col)
    face([base,right,mid],col)
    face([left,mid,tip],col+1)
    face([mid,right,tip],col+1)
def grass(x,y,num,broad=False):
    for i in range(num):
        a=rnd(0,TAU)
        rad=rnd(.3,4)
        leaf(x+cos(a)*rad,y+sin(a)*rad,-.46,a,rnd(3,9) if broad else rnd(1.2,4.7),
             rnd(3,10),rnd(1.2,3.1) if broad else rnd(.43,1.02),pick([24,25,26] if broad else [16,17,18,19,20,23]))
for i in range(3):
    grass(0,0,[17,23,15][i],i==2)
    save('Grass'+str(i))
for i in range(2):
    grass(0,0,13,True)
    for j in range(5):
        a=j*2.41
        x,y=cos(a)*rnd(2,7),sin(a)*rnd(2,7)
        z=rnd(7,12)
        leaf(x,y,0,a,1,z,.46,25)
        for k in range(6):
            b=k*TAU/6+a
            u,v=cos(b),sin(b)
            face([(x,y,z),(x+1.6*u+.74*v,y+1.6*v-.74*u,z+.35),(x+2.2*u,y+2.2*v,z+.6),
                  (x+1.6*u-.74*v,y+1.6*v+.74*u,z+.35)],30 if i==0 else 28)
        face([(x+.85*cos(k*TAU/6),y+.85*sin(k*TAU/6),z+.34) for k in range(6)],28 if i==0 else 31)
    save('Bloom'+str(i))
for j in range(8):
    x,y=rnd(-7,7),rnd(-6,6)
    h=rnd(12,22)
    leaf(x,y,0,j,1,h,.8,33)
    for k in range(4):leaf(x,y,h*.64+1.3*k,j+pi*k,rnd(1.6,3),3,1.15,34+k%2)
save('Wheat')
for j in range(5):
    x,y=rnd(-13,13),rnd(-5,5)
    face([(x-3,y,0),(x,y-.45,0),(x+3,y,0),(x,y+.45,0)],39)
save('Ripple')
tex.pack()
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'MeadowProps.blend'))
# Instances remain editable by kind in UE, never joined to the ground.
f=dict(np.load(OUT/'fields.npz'))
def at(name,x,y):
    m=f[name]
    u,v=(x+2560)*(len(m)-1)/5120,(y+2560)*(len(m)-1)/5120
    i,j=int(u),int(v)
    s,t=u-i,v-j
    return float((m[j,i]*(1-s)+m[j,i+1]*s)*(1-t)+(m[j+1,i]*(1-s)+m[j+1,i+1]*s)*t)
pieces=defaultdict(list)
def add(name,x,y,z=0,sc=1,yaw=None):
    pieces[name].append([round(x,2),round(y,2),round(z,2),round(rnd(0,360) if yaw is None else yaw,2),round(sc,3)])
def variant(tag):return tag+str(random.randrange(3))
def plant(x,y,force=False):
    z=at('land',x,y)
    if z<-.6 or at('farm',x,y)>-3 or at('road',x,y)<5: return
    a=random.random()
    name=('Bloom'+str(random.randrange(2)) if a<(.34 if force else .065) else variant('Grass'))
    add(name,x,y,z,rnd(.74,1.32) if force else rnd(.45,.93))

accents=json.loads((OUT/'accents.json').read_text())
for (x,y),(tx,ty),shop,angle in accents['aprons']:
    length=hypot(tx-x,ty-y)
    ux,uy=(tx-x)/max(1,length),(ty-y)/max(1,length)
    if shop:
        for j in range(3):
            for i in range(-2,3):
                if i==2 and j>0:continue
                a=i*23+rnd(-2,2)+j%2*8
                b=19*j+6+rnd(-2,2)
                add(variant('Paver'),x+a*cos(angle)-b*sin(angle),y+b*cos(angle)+a*sin(angle),0,rnd(.88,1.24),rnd(-28,28))
    else:
        for j in range(8,int(min(length,98)),23):
            a=j+rnd(-2,2)
            b=rnd(-5,5)
            add(variant('Paver'),x+a*ux-b*uy,y+a*uy+b*ux,0,rnd(.8,1.12))
actors=json.loads((OUT/'actors.json').read_text())
for label,name,(x,y,_),yaw,origin,box in actors:
    if name.startswith('building_') and name!='building_grain':
        for sign in [-1,1]:
            a=math.radians(yaw)
            size=85 if 'tavern' in name else 43
            for dist in [-.61,.59]:
                cx=x+size*(sign*cos(a)-dist*sin(a))
                cy=y+size*(sign*sin(a)+dist*cos(a))
                if at('road',cx,cy)>4:
                    add(variant('Boulder'),cx,cy,0,rnd(.42,.97))
                for _ in range(10):plant(cx+rnd(-24,24),cy+rnd(-21,21),True)
    elif name.startswith('tree') or name.startswith('rock'):
        for _ in range(7):
            plant(x+rnd(-39,39),y+rnd(-39,39),True)
for _ in range(680):
    x,y=rnd(-1720,1720),rnd(-1610,1610)
    for i in range(random.randrange(4,11)):
        plant(x+rnd(-27,27),y+rnd(-27,27),i<2)
for _ in range(10000):
    x,y=rnd(-885,720),rnd(-700,770)
    d=at('road',x,y)
    if -12<d<6 and at('land',x,y)>-.1:
        if random.random()<.62:add(variant('Gravel'),x,y,0,rnd(.36,.99))
        for i in range(4):plant(x+rnd(-14,14),y+rnd(-14,14),i==0)
# Broken groups of stones and rushes along the shelf, preserving open water.
for j in range(2000):
    x,y=rnd(-1010,430),rnd(235,1370)
    d=at('coast',x,y)
    z=at('land',x,y)
    if -4<d<28 and random.random()<.57:
        for _ in range(random.randrange(1,5)):
            a,b=x+rnd(-17,17),y+rnd(-17,17)
            add(variant('Boulder'),a,b,at('land',a,b)-1,rnd(.35,1.16))
        for _ in range(8):
            a,b=x+rnd(-21,21),y+rnd(-21,21)
            if at('land',a,b)>-16:
                add(variant('Grass'),a,b,at('land',a,b)-.5,rnd(.7,1.68))
    elif d<-28 and random.random()<.06:
        add('Ripple',x,y,-19.65,rnd(.45,1.0),-36+rnd(-5,5))
for j in range(1650):
    x,y=rnd(-790,780),rnd(-720,730)
    if at('land',x,y)>-.01 and at('road',x,y)>6 and at('farm',x,y)<0:
        add('Grass'+str(j%2),x,y,0,rnd(.2,.52))
for row in range(-74,5):
    for col in range(-47,63):
        x,y=col*17+rnd(-2,2),row*16+rnd(-2,2)
        if at('farm',x,y)>-2 and at('road',x,y)>6:
            add('Wheat',x,y,0,rnd(.68,1.05))
(OUT/'placements.json').write_text(json.dumps(pieces))
print('scatter counts',{k:len(v) for k,v in pieces.items()})
