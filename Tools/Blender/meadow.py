"""Build a miniature continuous residential landscape with Blender 5.2 in background.
Input: v3 editor actor snapshot and layout. UE centimetres, converted to metres for glTF.
"""
import bpy, sys, os, json, math, random
from pathlib import Path
import numpy as np
from math import sin, cos, pi, hypot, atan2, radians

ROOT = Path(__file__).resolve().parents[2]
OUT = ROOT/'Saved/Terrain'
layout = json.loads((ROOT/'Design/TownPlan/TownLayout_ResidentialDraft_v3.json').read_text(encoding='utf-8-sig'))
actors = json.loads((OUT/'actors.json').read_text())
bpy.ops.wm.read_factory_settings(use_empty=True)
random.seed(12028)
rng = np.random.default_rng(7712)
rnd = random.uniform
pick = random.choice
span, step = 2560, 10
def xy(key):
    q,r = map(int,key.split(','))
    return (200*q+100*r,173.20508*r)

def clip(a): return np.clip(a,0,1)
def smooth(t):
    t=clip(t)
    return t*t*(3-2*t)
def sample(m,x,y):
    u=clip((x+span)/(2*span))*(m.shape[1]-1.001)
    v=clip((y+span)/(2*span))*(m.shape[0]-1.001)
    i,j=np.int32(u),np.int32(v)
    s,t=u-i,v-j
    return (m[j,i]*(1-s)+m[j,i+1]*s)*(1-t)+(m[j+1,i]*(1-s)+m[j+1,i+1]*s)*t
def noise(n):
    return rng.uniform(-1,1,(n,n)).astype('f')
def field(k):
    a=np.linspace(-span,span,k,dtype='f')
    return np.meshgrid(a,a)
def distseg(x,y,a,b):
    u,v=b[0]-a[0],b[1]-a[1]
    t=clip(((x-a[0])*u+(y-a[1])*v)/max(u*u+v*v,0.001))
    return np.hypot(x-a[0]-t*u,y-a[1]-t*v)

# Signed lake profile. A sum of radial falloffs joins the former pond cells
# into bays. Protect the island, the well and entrances from shoreline creep.
X,Y=field(2*span//step+1)
lake=np.zeros_like(X)
for key in layout['lake']['water_cells']:
    a,b=xy(key)
    lake+=np.exp(-((X-a)**2+(Y-b)**2)/(2*103**2))
ix,iy=xy(layout['lake']['islet_cells'][0])
coast=(0.86-lake)*148 + 11*sample(noise(75),X,Y)+5*sample(noise(166),X,Y)
coast=np.maximum(coast,96-np.hypot(X-ix,Y-iy)+6*np.cos(Y/26))
buildings=[a for a in actors if a[1].startswith('building_') and a[1]!='building_grain']
for _,_,(x,y,z),_,_,_ in buildings:
    coast=np.maximum(coast,84-np.hypot(X-x,Y-y))
# A gently sloping grass lip, a sandy shelf and a shallow lake bed.
Z=-31+31*smooth((coast+19)/51)
Z+=smooth((np.hypot(X,Y)-1540)/650)*(38+32*sample(noise(17),X,Y))
waterZ=-20
strips=[]
for j in range(len(Y)-1):
    inside=(Z[j]+Z[j+1])*.5 < waterZ+3
    edges=np.flatnonzero(np.diff(np.r_[False,inside,False].astype('i')))
    for left,right in edges.reshape(-1,2):
        strips.append([int((left+right-1)*step/2-span),j*step-span+step//2,(right-left)*step,step])
(OUT/'bank.json').write_text(json.dumps(strips,default=int))
print('BANK strips',len(strips), 'minmax',Z.min(),Z.max(),flush=True)

# Roads through the original junctions. Quadratic variation keeps long paths
# from reading as a former grid. Walkways and entrance aprons are a second pass.
routes=[
 [(-620,0),(-495,167),(-405,331),(-195,354),(-94,176),(105,178),(222,347)],
 [(-210,-375),(-120,-175),(100,-173),(207,4),(101,173)],
 [(100,-174),(192,-351)],[(202,0),(430,4)],
 [(-85,170),(-165,152)],
 [(96,176),(44,133),(14,86)],
 [(181,-350),(267,-474),(487,-493),(532,-622)],
 [(210,352),(293,440),(345,581),(393,665)],
 [(-194,349),(-365,459),(-326,590),(-245,676)],
 [(-623,0),(-716,52),(-811,154)],
 [(-210,-375),(-259,-603),(-386,-680)]]
def curves(pts):
    points=[pts[0]]+pts+[pts[-1]]
    path=[]
    for a,b,c,d in zip(points,points[1:],points[2:],points[3:]):
        for j in range(6):
            t=j/6
            path.append(tuple(q+.5*((r-p)*t+(2*p-5*q+4*r-s)*t*t+(3*q-p-3*r+s)*t**3) for p,q,r,s in zip(a,b,c,d)))
    return path+[pts[-1]]
paths=[curves(p) for p in routes]
tx,ty=field(1025)
road=np.full_like(tx,1e4)
def paint_line(a,b,w):
    i,j=(int((min(p,q)+span-w-48)/5) for p,q in zip(a,b))
    k,l=(int((max(p,q)+span+w+48)/5) for p,q in zip(a,b))
    box=np.s_[j:l,i:k]
    road[box]=np.minimum(road[box],distseg(tx[box],ty[box],a,b)-w)
for n,p in enumerate(paths):
    for a,b in zip(p,p[1:]): paint_line(a,b, (35 if n<4 else 24)+3*sin(a[0]/78))
aprons=[]
for _,name,(x,y,_),yaw,_,half in buildings:
    angle=radians(yaw)
    dx,dy=-sin(angle),cos(angle)
    shop='tavern' in name
    size=99 if shop else (48 if 'home' in name else 54)
    a=x+size*dx,y+size*dy
    b=x+(size+95)*dx,y+(size+95)*dy
    nearest=min((v for p in paths for v in p),key=lambda v:hypot(v[0]-b[0],v[1]-b[1]))
    end=nearest if hypot(nearest[0]-a[0],nearest[1]-a[1])<178 else (a[0]+60*dx,a[1]+60*dy)
    paint_line(a,end,24 if shop else 14)
    aprons.append((a,end,shop,angle))
# Soft-edged farm beds with continuous rows, not raised hexagonal platforms.
farm=np.zeros_like(tx)
for key in layout['farmland']['crop_keys']:
    a,b=xy(key)
    farm+=np.exp(-((tx-a)**2+(ty-b)**2)/(2*103**2))
fieldsoil=(farm-.9)*105
road+=sample(noise(121),tx,ty)*6 +sample(noise(311),tx,ty)*3
shade=sample(noise(23),tx,ty)*.16+sample(noise(93),tx,ty)*.115+sample(noise(248),tx,ty)*.069
shore=np.maximum(0,1-smooth((sample(coast,tx,ty)-1)/35))
np.savez(OUT/'fields.npz',land=Z,coast=coast,road=road,farm=fieldsoil)
(OUT/'accents.json').write_text(json.dumps(dict(paths=paths,aprons=aprons)))
# Parameterized albedo baked in Blender. No source photos or external textures.
def bake():
    size=4096
    canvas=np.empty((size,size,4),'f')
    fine=noise(1800)
    for j in range(0,size,128):
        x=(-span+(np.arange(size,dtype='f')+.5)*(2*span/size))[None,:]
        y=(span-(np.arange(j,j+128,dtype='f')+.5)*(2*span/size))[:,None]
        fleck=sample(fine,x,y)
        speck=rng.standard_normal((128,size),dtype='f')
        s=sample(shade,x,y)
        d=sample(road,x,y)+4.6*fleck+2.7*speck
        dirt=1-smooth((d+3)/8)
        sand=sample(shore,x,y)
        crop=smooth((sample(fieldsoil,x,y)+6*fleck+3*speck)/20)
        furrows=(.55+.45*np.cos((x+2*np.sin(y/46))*2*pi/17))
        target=canvas[j:j+128]
        grass=(1+s*1.55+.26*fleck+.17*speck)
        dust=(1+.56*s+.095*fleck+.063*speck)*(.7+.30*clip(-d/16))
        for k in range(3):
            g=[.141,.309,.029][k]*grass
            g+=s*[.089,.033,-.016][k]
            v=g*(1-dirt)+[.63,.345,.145][k]*dust*dirt
            v=v*(1-crop)+[.47,.226,.07][k]*(.58+.46*furrows+.07*fleck+.04*speck)*crop
            v=v*(1-sand)+[.63,.438,.208][k]*(1+.075*speck+.08*fleck)*sand
            target[:,:,k]=np.maximum(.008,v)
        target[:,:,3]=1
    return texture('MeadowAlbedo',canvas)
def texture(name,data):
    img=bpy.data.images.new(name,width=data.shape[1],height=data.shape[0],alpha=False,float_buffer=True)
    img.pixels.foreach_set(np.ascontiguousarray(data,'f').ravel())
    img.file_format='PNG'
    img.filepath_raw=str(OUT/(name+'.png'))
    scene=bpy.context.scene
    scene.view_settings.view_transform='Standard'
    scene.render.image_settings.file_format='PNG'
    scene.render.image_settings.color_depth='8'
    scene.render.image_settings.color_mode='RGB'
    img.save_render(img.filepath_raw,scene=scene)
    bpy.data.images.remove(img)
    img=bpy.data.images.load(str(OUT/(name+'.png')))
    img.pack()
    print('Baked',name,flush=True)
    return img

def surface(name,x,y,z):
    rows,cols=x.shape
    pos=np.column_stack((x.ravel(),-y.ravel(),z.ravel()))*.01
    idx=np.arange(rows*cols).reshape(rows,cols)[:-1,:-1].ravel()
    faces=np.column_stack((idx,idx+cols,idx+cols+1,idx+1))
    uv=np.column_stack((.5+x.ravel()/(2*span),.5-y.ravel()/(2*span)))
    return obj(name,pos.tolist(),faces.tolist(),uv,True)

def obj(name,verts,faces,uv,smooth_faces=False):
    me=bpy.data.meshes.new(name)
    me.from_pydata(verts,[],faces)
    me.update()
    ids=np.empty(len(me.loops),'i')
    me.loops.foreach_get('vertex_index',ids)
    me.uv_layers.new(name='UVMap').data.foreach_set('uv',np.asarray(uv,'f')[ids].ravel())
    if smooth_faces: me.polygons.foreach_set('use_smooth',np.ones(len(faces),bool))
    o=bpy.data.objects.new(name,me)
    bpy.context.collection.objects.link(o)
    print('mesh',name,len(verts),len(faces),flush=True)
    return o

def backdrop(v):
    return v+np.sign(v)*np.maximum(0,np.abs(v)-2080)*2
ground=surface('MeadowLand',backdrop(X),backdrop(Y),Z)
# A level water surface with gradual changes in apparent depth.
y0,x0=np.where(Z<=-19)
sl=np.s_[y0.min()-3:y0.max()+4,x0.min()-3:x0.max()+4]
WX,WY=X[sl],Y[sl]
water=surface('MeadowLake',WX,WY,0*WX+waterZ)
def lake_bake():
    x,y=field(1024)
    c=sample(coast,x,y)
    depth=smooth((-c+3)/68)
    ripple=np.sin(x*.26+np.cos(y*.16)+y*1.8+2*np.cos(y*.3))
    shimmer=.06*ripple+.07*sample(noise(285),x,y)+.09*sample(noise(48),x,y)
    pixels=np.empty((*x.shape,4),'f')
    for k,(lo,hi) in enumerate(zip([.11,.545,.426],[.013,.189,.195])):
        pixels[:,:,k]=(lo+(hi-lo)*depth)*(1+shimmer)
    pixels[:,:,3]=1
    return texture('LakeAlbedo',pixels[::-1])
land_tex=bake()
water_tex=lake_bake()
def save_mesh(o,img,roughness=.85):
    mat=bpy.data.materials.new('Mat_'+o.name)
    mat.use_nodes=True
    tree=mat.node_tree
    shader=tree.nodes.get('Principled BSDF')
    tex=tree.nodes.new('ShaderNodeTexImage')
    tex.image=img
    tex.location=(-400,240)
    tree.links.new(tex.outputs['Color'],shader.inputs['Base Color'])
    shader.inputs['Roughness'].default_value=roughness
    o.data.materials.append(mat)
    bpy.ops.object.select_all(action='DESELECT')
    o.select_set(True)
    bpy.context.view_layer.objects.active=o
    bpy.ops.export_scene.gltf(filepath=str(OUT/(o.name+'.glb')),export_format='GLB',use_selection=True,
        export_yup=True,export_materials='NONE',export_texcoords=True,export_normals=True)
save_mesh(ground,land_tex)
save_mesh(water,water_tex,.23)
bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'Meadow.blend'))
