"""Golden field. Execute in Blender after meadow.py. UE cm and downward positive Y.
Terrain generation never reads the current planting stage or seed identity.
"""
from pathlib import Path
import bpy, numpy as np, json, random, math
from math import sin,cos,pi,tau
from mathutils import Vector as V
root=Path(__file__).resolve().parents[2]
tmp=root/'Saved/Terrain'
out=tmp/'Farm'
out.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
fields=dict(np.load(tmp/'fields.npz'))
layout=json.loads((root/'Design/TownPlan/TownLayout_ResidentialDraft_v3.json').read_text(encoding='utf-8-sig'))
keys=layout['farmland']['crop_keys']
centers={}
for key in keys:
    q,r=map(int,key.split(','))
    centers[key]=(200*q+100*r,r*173.20508)
assert len(centers)==len(keys)==22
rd=random.Random(2541)
rnd=rd.uniform
gen=np.random.default_rng(1099)
def smooth(t):
    q=np.clip(t,0,1)
    return q*q*(3-2*q)
def sample(name,x,y):
    a=fields[name]
    u,v=(x+2560)/5,(y+2560)/5
    i,j=np.asarray(u,dtype='i'),np.asarray(v,dtype='i')
    s,t=u-i,v-j
    return (a[j,i]*(1-s)+a[j,i+1]*s)*(1-t)+(a[j+1,i]*(1-s)+a[j+1,i+1]*s)*t
def rowpos(x,y):
    return x+.18*y+20*np.sin(.011*y+.002*x)+5*np.cos(.023*y-.003*x)
def dist(x,y,points):
    ans=1.e6
    for (a,b),(c,d) in zip(points,points[1:]):
        u,v=c-a,d-b
        t=np.clip(((x-a)*u+(y-b)*v)/(u*u+v*v),0,1)
        ans=np.minimum(ans,(x-a-t*u)**2+(y-b-t*v)**2)
    return np.sqrt(ans)

def terrain(x,y):
    # Soft shoulders and gentle bends keep walking lanes distinct from planting rows.
    field=sample('farm',x,y)
    oldroad=sample('road',x,y)
    track=np.minimum.reduce([
        dist(x,y,[(-260,-604),(-239,-690),(-193,-753),(-107,-779),(4,-786),(112,-763),(218,-756),(370,-771),(482,-742),(535,-634)])-17,
        dist(x,y,[(-107,-779),(-82,-706),(-90,-652),(-126,-565)])-12,
        dist(x,y,[(115,-772),(102,-854),(128,-948)])-12,
        dist(x,y,[(-630,12),(-691,-112),(-695,-187),(-652,-285),(-598,-359),(-577,-485),(-536,-557),(-453,-637)])-16,
        dist(x,y,[(524,-621),(589,-525),(616,-421),(581,-353),(540,-260)])-13,
        dist(x,y,[(-892,-278),(-783,-284),(-652,-285),(-510,-259)])-11])
    ragged=1.1*np.sin(.14*x+.17*y)+.77*np.cos(.21*y-.12*x)
    gap=np.minimum(oldroad,track)+ragged
    crop=smooth((field-6+2*ragged)/18)*smooth((gap-3)/10)
    crest=(.5+.5*np.cos(rowpos(x,y)*tau/22))**.68
    # The apron sinks under v4 near the outer edge. Height remains under the 4 cm step.
    cover=smooth((field+9+2*ragged)/10)*smooth((oldroad+15)/12)
    h=-.85+cover*(1.16+crop*(.28+2.83*crest+.16*np.sin(x*.17+y*.09)))
    return h,crop,crest,gap,field

def png(name,buf):
    tex=bpy.data.images.new(name,buf.shape[1],buf.shape[0],alpha=False)
    tex.pixels.foreach_set(np.ascontiguousarray(np.clip(buf[::-1],0,1),dtype='f').ravel())
    tex.filepath_raw=str(out/(name+'.png'))
    tex.file_format='PNG'
    tex.save()
    tex.pack()
    return tex

def make_mat(tex):
    mat=bpy.data.materials.new(tex.name)
    mat.use_nodes=True
    tr=mat.node_tree
    img=tr.nodes.new('ShaderNodeTexImage')
    img.image=tex
    tr.links.new(img.outputs['Color'],tr.nodes['Principled BSDF'].inputs['Base Color'])
    tr.nodes['Principled BSDF'].inputs['Roughness'].default_value=.88
    return mat
def write_mesh(name,verts,polys,coords,mat,soft=False):
    me=bpy.data.meshes.new(name)
    me.from_pydata(verts,[],polys)
    me.update()
    ids=np.empty(len(me.loops),'i')
    me.loops.foreach_get('vertex_index',ids)
    me.uv_layers.new(name='FarmUV').data.foreach_set('uv',np.asarray(coords,'f')[ids].ravel())
    if soft: me.polygons.foreach_set('use_smooth',np.ones(len(polys),bool))
    me.materials.append(mat)
    ob=bpy.data.objects.new(name,me)
    bpy.context.collection.objects.link(ob)
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active=ob
    bpy.ops.export_scene.gltf(filepath=str(out/(name+'.glb')),export_format='GLB',use_selection=True,
        export_yup=True,export_materials='NONE',export_texcoords=True,export_normals=True)
    print('FARM mesh',name,len(me.polygons),flush=True)
    return ob

# 2048 x 1280 cm crop of the same coordinate system as MeadowLand.
def soil():
    tex=np.ones((2048,4096,4),'f')
    for j in range(0,2048,64):
        x=-1024+(np.arange(4096,dtype='f')[None,:]+.5)*.5
        y=-1110+(np.arange(j,j+64,dtype='f')[:,None]+.5)*.625
        h,c,r,gap,edge=terrain(x,y)
        fine=gen.normal(0,1,size=h.shape)
        lumps=(np.sin(.4*x+np.cos(.47*y))*np.cos(.71*y+.3*x)+.47*np.cos(x*1.7+y*.86))
        tone=np.sin(.06*x)*np.cos(.07*y)+.45*np.cos(.12*x-.044*y)
        path=smooth((3-gap+.8*fine)/7)
        soilw=np.clip(c+.054*fine+.04*lumps,0,1)
        fleck=np.maximum(0,fine-1.22)
        for k in range(3):
            grass=[.357,.435,.108][k]*(1+.17*lumps+.16*fine+.092*tone)
            road=[.787,.575,.338][k]*(1+.041*lumps+.042*fine+.031*tone)
            dirt=([.339,.199,.108][k]+[.246,.175,.105][k]*r)*(
                 1+.090*lumps+.073*fine+.064*tone)+.048*fleck
            margin=grass*(1-path)+road*path
            tex[j:j+64,:,k]=(margin*(1-soilw)+dirt*soilw)
    mat=make_mat(png('FieldSoil',tex))
    x,y=np.meshgrid(np.arange(-1024,1025,2,dtype='f'),np.arange(-1110,171,2,dtype='f'))
    z=terrain(x,y)[0]
    ids=np.arange(z.size).reshape(z.shape)
    n=z.shape[1]
    a=ids[:-1,:-1].ravel()
    faces=np.column_stack((a,a+n,a+n+1,a+1))
    faces=faces[z.ravel()[faces].max(axis=1)>-.7]
    keep,idx=np.unique(faces.ravel(),return_inverse=True)
    xx,yy=x.ravel()[keep],y.ravel()[keep]
    coords=np.column_stack(((xx+1024)/2048,1-(yy+1110)/1280))
    verts=np.column_stack((xx,-yy,z.ravel()[keep]))*.01
    assert min(xx)>-1024 and max(xx)<1024 and min(yy)>-1110 and max(yy)<170
    write_mesh('FieldBeds',verts.tolist(),idx.reshape(-1,4).tolist(),coords,mat,True)
soil()

# Stamps on the ridge crests. Divide continuous rows into stable logical plots.
stamps={k:[] for k in centers}
xx,yy=np.meshgrid(np.arange(-60,50)*22,np.arange(-1070,111,14.5))
px=xx-.18*yy
for _ in range(6):px=px+xx-rowpos(px,yy)
h,c,crest,gap,edge=terrain(px,yy)
for x,y,z in zip(px[c>.93],yy[c>.93],h[c>.93]):
    # No state-dependent placement, so subsequent mesh changes retain the same roots.
    dx=x+10*sin(y/60)
    dy=y+11*cos(x/70)
    key=min(keys,key=lambda k:(dx-centers[k][0])**2+(dy-centers[k][1])**2)
    a=-.18-.22*cos(y*.011+x*.002)+.115*sin(y*.023-x*.003)
    stamps[key].append([round(float(q),3) for q in
                        (x+rnd(-.53,.53),y+rnd(-1.5,1.5),z-.22,90-math.degrees(math.atan(a))+rnd(-6,6),rnd(.89,1.1))])
assert all(stamps.values()),[k for k in keys if not stamps[k]]
(out/'plots.json').write_text(json.dumps(stamps))
print('FARM stamps',{k:len(v) for k,v in stamps.items()},flush=True)

# Palette gradients along the blade, stalk and grains. No stage is baked into the field.
palette=np.ones((512,512,4),'f')
for i,(lo,hi) in enumerate([('924E0C','FFC338'),('D88F16','FFDD47'),('EEA423','FFEE88'),
        ('295411','AFD93B'),('536B0C','D0E555'),('204618','91C330'),
        ('301710','A06636'),('915621','FFE39C')]):
    low=np.array(list(bytes.fromhex(lo)))/255
    high=np.array(list(bytes.fromhex(hi)))/255
    palette[:,64*i:64*i+64,:3]=low+(high-low)*np.linspace(1,0,512)[:,None,None]
m=make_mat(png('CropColor',palette))
verts=[]; polys=[]; uv=[]
Z=V((0,0,1))
def face(ps,color,t):
    polys.append(list(range(len(verts),len(verts)+len(ps))))
    verts.extend(tuple(p*.01) for p in ps)
    uv.extend([((color+.5)/8,.05+.90*v) for v in t])
def finish(name,i):
    ob=write_mesh(name,verts,polys,uv,m)
    ob.location=(-.55+.4*i,0,.06)
    verts.clear();polys.clear();uv.clear()
def d(a):return V((cos(a),sin(a),0))
def blade(p,a,H,L,w,k):
    q=d(a); s=Z.cross(q)
    mid=p+.37*L*q+H*.86*Z
    tip=p+L*q+H*.97*Z
    for side in [-1,1]:
        edge=mid+w*side*s
        top=mid+Z*w*.52
        face([p,edge,top],k,[.02,.58,.81])
        face([edge,tip,top],k,[.58,1,.81])
def seed(x,y):
    center=V((x,y,.26))
    for i in range(9):
        a,b=d(i*tau/9),d((i+1)*tau/9)
        face([center,center+2.85*a+Z*.47,center+2.85*b+Z*.47],6,[.28,.68,.66])
        face([center+2.85*a+Z*.47,center+3.56*a-Z*.66,center+3.56*b-Z*.66,center+2.85*b+Z*.47],6,[.85,.36,.34,.77])
    for j in range(2):
        p=center+V((j*1.78-.88,0,.49))
        axis=d(.87+j*1.64)
        ring=[p+axis*1.51,p+.79*Z.cross(axis),p-axis*1.51,p-.79*Z.cross(axis)]
        for i in range(4):
            face([ring[i-1],ring[i],p+.84*Z],7,[.46,.68,.97])
seed(0,0)
finish('WheatSown',0)
for i in range(7):
    blade(V((0,0,-.64)),i*2.4,rnd(7.4,13.6),rnd(3.6,7),rnd(1.24,2.07),3+i%3)
for i in range(3):
    blade(V((2.6,1.7,-.64)),i*2.4,rnd(4.4,7),rnd(1.4,3.85),.81,4)
finish('WheatYoung',1)

def head(p,a,H):
    lean=d(a)
    lateral=Z.cross(lean)
    start=p+V((1.6,0,H-10))+lean*1.65
    axis=(Z+lean*.16+V((.51,0,0))).normalized()
    for q in (lean,lateral):
        face([p-q*.75,p+q*.75,start+q*.51,start-q*.51],0,[.19,.12,.99,.94])
    for i in range(4):
        stalk=p.lerp(start,i*.17)
        blade(stalk,a+i*2.4,H*(.60-i*.041),rnd(2.6,5.8),rnd(1.24,1.9),i%2)
    # Interleaved pairs of faceted grains with individual sunlit crowns.
    for i in range(5):
        core=start+axis*1.85*i
        wing=lateral if i%2 else axis.cross(lateral)
        for sign in [-1,1]:
            q=wing*sign
            side=axis.cross(q)
            crown=core+q*.91+axis*1.55
            tip=core+axis*4.1+q*1.45
            ring=[crown+side*1.4,crown+q*1.11,crown-side*1.4,crown-q*.99]
            for j in range(4):
                face([core,ring[j-1],ring[j]],1+int(i>2),[.18,.62,.71])
                face([tip,ring[j],ring[j-1]],1+int(i>2),[.98,.71,.62])
    face([start+axis*8-lateral*.41,start+axis*8+lateral*.41,start+axis*12],2,[.52,.66,.98])
for j in range(8):
    a=j*2.4
    p=d(a)*(6.25 if j>2 else 2.86)-Z*1.86
    head(p,a,rnd(29,34))
finish('WheatGold',2)
bpy.ops.wm.save_as_mainfile(filepath=str(out/'Farm.blend'))
