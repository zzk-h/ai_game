"""Blender 5.2. Miniature town model set, source dimensions in cm.
Run headless after v4. UE imports each prop separately with its shared atlas.
"""
from pathlib import Path
from math import sin, cos, pi, tau, sqrt, exp, radians
from mathutils import Vector as V
import bpy, bmesh, numpy as np, random, json

root=Path(__file__).resolve().parents[2]
out=root/'Saved/Terrain/Atelier'
out.mkdir(parents=True,exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
rng=random.Random(2408)
rnd=rng.uniform
pick=rng.choice
# Each tile stores a gradient along V. The atlas has a matching linear surface map.
swatches=[
'324916 A8C833','506611 D7DB43','305714 80AD2E','64831A C9E850',
'143B20 659137','1C5023 8FAF3A','204629 70A644','284E18 B0BF34',
'4B2616 A26732','63321C E7A54B','492C1A 955526','805339 DCA052',
'78421C D69C49','905122 F3B257','8C501F FFD778','BC7436 F7CA75',
'C19A48 FFFFF5','E77F0A FFE445','AA4808 FFB616','EDA20B FFE372',
'3F413A 9D9684','595250 B5AC98','5B524F D0BDA3','766356 E4CDB3',
'47600E C0C725','364922 89A51F','897C5A D7C89F','706C55 BEBD86',
'791205 F44423','8D220C FF6C22','819010 ECE535','B54404 FF9120',
'83410F EBA536','B67518 F9CB49','B77C20 FFE393','8D4C13 EEB35A',
'262533 65606A','3B393D BAAD9C','313139 989493','24232B 564D48',
'512811 B4652A','723916 DB883C','733E20 E6AA60','53321C 975323',
'AF642A FFAD47','485D0A A5C125','315515 85B733','D4700A FFF0A7']
N=2048
arr=np.ones((N,N,4),'f')
phys=np.ones_like(arr)
seed=np.random.default_rng(1988)
Y,X=np.mgrid[0:256,0:256]/255
for i,pair in enumerate(swatches):
    x,y=i%8*256,i//8*256
    a,b=[np.array(list(bytes.fromhex(s)))/255 for s in pair.split()]
    t=np.clip((Y-.08)/.84,0,1)
    tile=arr[y:y+256,x:x+256,:3]
    grain=seed.normal(0,.009,(256,256))
    wave=X*138+np.sin(9*Y+X*17)*1.6+np.sin(16*Y-X*24)*.6
    if i in range(8,16) or i in range(40,44):
        grain+=.033*np.sin(wave)+.017*np.sin(wave*2.54)+.028*np.sin(wave*.38)
    elif 20<=i<=27 or 36<=i<=39:
        grain+=seed.normal(0,.026,(256,256))+.017*np.sin(22*X+6*np.sin(Y*7))*np.cos(Y*22-X*17)
    elif i<8:
        grain+=.015*np.cos(wave)+.018*np.sin(X*25+Y*4)
    tile[:]=a+(b-a)*t[:,:,None]+grain[:,:,None]
    props=phys[y:y+256,x:x+256]
    props[:,:,0]=(.39 if 36<=i<=39 else .48 if 28<=i<=31 else .80)-grain*.56
    props[:,:,1]=.68 if 36<=i<=39 else 0.
    props[:,:,2]=.65+.35*t

def texture(name,buf):
    im=bpy.data.images.new(name,N,N,alpha=False)
    im.pixels.foreach_set(np.clip(buf,0,1).ravel())
    im.file_format='PNG'
    im.filepath_raw=str(out/(name+'.png'))
    im.save()
    im.pack()
    return im

albedo=texture('AtelierColor',arr)
surface=texture('AtelierFinish',phys)
surface.colorspace_settings.name='Non-Color'
mat=bpy.data.materials.new('Atelier')
mat.use_nodes=True
nodes=mat.node_tree.nodes
wire=mat.node_tree.links.new
paint=nodes.new('ShaderNodeTexImage')
paint.image=albedo
paint.location=(-640,300)
props=nodes.new('ShaderNodeTexImage')
props.image=surface
props.location=(-660,-80)
split=nodes.new('ShaderNodeSeparateColor')
split.location=(-340,-90)
bsdf=nodes.get('Principled BSDF')
wire(paint.outputs['Color'],bsdf.inputs['Base Color'])
wire(props.outputs['Color'],split.inputs[0])
wire(split.outputs[0],bsdf.inputs['Roughness'])
wire(split.outputs[1],bsdf.inputs['Metallic'])
del arr,phys
Z=V((0,0,1))
def radial(a):
    return V((cos(a),sin(a),0))
def sat(v):
    return max(0,min(1,v))
verts,faces,uv,soft,models=[],[],[],[],{}
def poly(pts,c,t=.75,smooth=False,u=None):
    n=len(pts)
    offset=len(verts)
    faces.append(tuple(range(offset,offset+n)))
    if isinstance(t,(float,int)): t=[t]*n
    for j,p in enumerate(pts):
        verts.append(tuple(v*.01 for v in p))
        xx=.5+.43*sin(.119*p[0]+.068*p[1]+.012*p[2]) if u is None else u[j]
        uv.append(((c%8+.09+.82*sat(xx))/8,(c//8+.09+.82*sat(t[j]))/8))
    soft.append(smooth)

def bridge(low,high,c,l,h,smooth=True,loop=True):
    n=len(low)
    for j in range(n if loop else n-1):
        k=(j+1)%n
        a=[l]*n if isinstance(l,(int,float)) else l
        b=[h]*n if isinstance(h,(int,float)) else h
        poly([low[j],low[k],high[k],high[j]],c,[a[j],a[k],b[k],b[j]],smooth,
             [j/n,(j+1)/n,(j+1)/n,j/n])

def loft(p,r,h,c,levels,n=10,ratio=1,smooth=True):
    for j,(z,w,t) in enumerate(levels):
        ring=[V(p)+V((r*w*cos(i*tau/n),r*w*ratio*sin(i*tau/n),z*h)) for i in range(n)]
        if not j: poly(ring[::-1],c,t)
        else: bridge(old,ring,c,prev,t,smooth)
        old,prev=ring,t
    poly(ring,c,t)

def tube(path,r,c,n=6,ratio=1,hint=None,lum=.76):
    path=list(map(V,path))
    for j,p in enumerate(path):
        tangent=(path[min(j+1,len(path)-1)]-path[max(j-1,0)]).normalized()
        if hint is not None: v=V(hint)
        elif not j: v=Z if abs(tangent.z)<.95 else V((1,0,0))
        v=(v-tangent*tangent.dot(v)).normalized()
        w=tangent.cross(v)
        size=r[j] if isinstance(r,list) else r
        ring=[p+size*(v*cos(i*tau/n)+w*ratio*sin(i*tau/n)) for i in range(n)]
        t=lum[j] if isinstance(lum,list) else lum
        if not j: poly(ring[::-1],c,t)
        else: bridge(old,ring,c,prev,t)
        old,prev=ring,t
    poly(ring,c,t)

def bead(p,r,c,ratio=1,n=7,xy=1):
    loft(V(p)-Z*(r*ratio),r,2*r*ratio,c,[(0,.2,.18),(.22,.83,.43),(.56,1,.68),(.86,.72,.88),(1,.24,1.)],n,xy)

def export(name):
    me=bpy.data.meshes.new(name)
    me.from_pydata(verts,[],faces)
    me.update()
    me.uv_layers.new(name='ColorSweep').data.foreach_set('uv',np.asarray(uv,'f').ravel())
    me.polygons.foreach_set('use_smooth',np.asarray(soft,bool))
    me.materials.append(mat)
    ob=bpy.data.objects.new(name,me)
    bpy.context.collection.objects.link(ob)
    bm=bmesh.new()
    bm.from_mesh(me)
    bmesh.ops.remove_doubles(bm,verts=list(bm.verts),dist=.000001)
    bmesh.ops.triangulate(bm,faces=list(bm.faces))
    bm.to_mesh(me)
    bm.free()
    me.update()
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active=ob
    bpy.ops.export_scene.gltf(filepath=str(out/(name+'.glb')),export_format='GLB',use_selection=True,
       export_yup=True,export_materials='NONE',export_texcoords=True,export_normals=True)
    k=len(models)
    models[name]=len(me.polygons)
    ob.location=((k%5)*1.04,(k//5)*1.06,0)
    verts.clear(); faces.clear(); uv.clear(); soft.clear()

# Curved blades, cup-shaped petals and heart-shaped clover leaves.
def blade(p,a,l,h,w,c,fold=True):
    d,s=radial(a),radial(a+pi/2)
    p=V(p)
    m=p+d*l*.34+Z*h*.70
    tip=p+d*l+Z*h
    if fold:
        crown=p+d*l*.71+Z*h*1.01
        for side in [-1,1]:
            edge=m+side*w*s
            mid=m+Z*w*.33
            lip=crown+side*w*s*.59
            spine=crown+Z*w*.15
            poly([p,mid,edge],c,[.06,.75,.49],True)
            poly([mid,spine,lip,edge],c,[.75,1.,.84,.49],True)
            poly([lip,spine,tip],c,[.84,1,.93],True)
    else:
        poly([p,m-w*s,tip,m+w*s],c,[0,.45,1,.64],True)

def clover(p,a,r):
    for j in range(3):
        d=radial(a+j*tau/3)
        s=Z.cross(d)
        root=V(p)
        for side in [-1,1]:
            pts=[root+r*(d*f+s*(side*y)+Z*z) for f,y,z in
                 [(0,0,0),(.54,0,.22),(.87,0,.29),(1,.24,.31),(.84,.53,.18),(.53,.54,.125)]]
            poly(pts,3 if j!=1 else 0,[.21,.83,.99,.91,.61,.39],True)

def tuft(k,n):
    for j in range(n):
        a=j*2.399+rnd(-.26,.26)
        d=rnd(.2,2.6)
        blade(radial(a)*d-Z*.4,a,rnd(2.4,6.7),rnd(4.8,9.3)-d*.48,
              rnd(.56,1.04) if k!=2 else rnd(.86,1.67),pick([0,1,2,2,3]),j<9)
for k in range(3):
    tuft(k,12+k*2)
    if k==2:
        for a in (.6,3.9): clover(radial(a)*5+5.35*Z,a,3.9)
    export('Herb'+str(k))

def bloom(p,r,k,phase):
    m=8 if not k else 5
    for i in range(m):
        d=radial(tau*i/m+phase)
        s=Z.cross(d)*(.78 if not k else 1.)
        petal=[p+r*(d*x+s*y+Z*z) for x,y,z in
            [(.15,0,0),(.54,-.30,.11),(.88,-.32,.21),(1.,0,.24),(.88,.32,.21),(.54,.30,.11)]]
        poly(petal,16+k,[.32,.84,.96,1.,.96,.84],True)
    loft(p-Z*.05,r*.29,r*.27,18+k,[(0,1,.62),(.66,.88,.94),(1,.48,1)],6)

for k in range(2):
    tuft(2,11)
    for j in range(4):
        a=j*2.4
        d=radial(a)
        p=d*(5.7 if j else 1)+Z*[13,9.1,10.5,8.2][j]
        s=Z.cross(d)*.19
        poly([-Z*.35-s,-Z*.35+s,p+s,p-s],2,[0,0,.75,.75])
        blade(d*2+Z*3,a+.9,3,3,.95,0,False)
        bloom(p,rnd(2.1,2.9) if not k else rnd(1.95,2.43),k,a)
    clover(V((-3,-5,4.9)),1.,3.6)
    export('Petals'+str(k))

# Independent overlapping scalloped boughs with raised spines and turned-under rims.
def pine(k):
    loft((0,0,-2),8,44,8,[(0,1.65,.15),(.17,1.22,.62),(.62,.89,.83),(1,.75,.32)],11,smooth=False)
    for i in range(7):
        d=radial(tau*i/7)
        tube([d*7+Z*14,d*9+Z*4,d*12-Z],[1.2,2.6,1],10,5,lum=.65)
    for j,(z,h,r,n) in enumerate([(23,32,32,13),(41,33,27,11),(61,27,21,10),(76,24,14,8)]):
        r*=[1,.92,1.05][k]
        c=[4,6,5][k] if j<2 else [5,6,7][k]
        # Dark underside and continuous core visible between adjacent tips.
        loft((0,0,z+.22),r,h,c,[(0,.72,.05),(.13,.69,.16),(.5,.323,.47),(.955,.025,.92)],n)
        for i in range(n):
            a=(i+j*.44)*tau/n
            reach=r*rnd(.948,1.026)
            drop=rnd(-1.35,1.15)
            tint=rnd(-.09,.09)
            for band,(v,w,light) in enumerate([(0,.864,.18),(.027,.967,.61),(.071,1,.71),(.146,.937,.54),(.4,.663,.62),(.72,.337,.84),(.978,.048,.95)]):
                row=[]; lit=[]
                for t in [-1,-.75,0,.75,1]:
                    edge=abs(t)**4
                    az=a+(t*1.08+.105*v)*pi/n
                    radius=reach*w*(1-.074*edge)
                    ht=z+h*v+(drop+1.16*edge-.3*cos(t*pi))*(1-v)**2
                    row.append(radial(az)*radius+Z*ht)
                    lit.append(light+tint-.19*edge+.07*(1-abs(t)))
                if band: bridge(prev,row,c,lt,lit,True,False)
                prev,lt=row,lit
            poly([row[0],row[2],row[4],Z*(z+h+.25)],c,.98,True)
    export('Fir'+str(k))
for k in range(3): pine(k)

def stone(p,r,h,k,n=8,hero=True):
    c=[21,22,20][k]
    profile=[(-.13,.74,.09),(.25,1,.35),(.71,.91,.65),(.935,.68,.83),(1,.56,.94)]
    vert=[(radial((i+rnd(-.2,.2))*tau/n)*rnd(.87,1.14),rnd(-.135,.14)) for i in range(n)]
    center=V(p)
    for j,(z,w,t) in enumerate(profile):
        ring=[]
        for i,(d,dz) in enumerate(vert):
            q=V((d.x*r*w,d.y*r*w*.89,h*(z+dz*(.85 if j<4 else .21)+d.x*.1*w)))
            ring.append(center+q+V((.12*r*z,-.11*r*z,0)))
        if not j: poly(ring[::-1],c,t)
        else:
            for i in range(n):
                shade=rnd(-.064,.046)
                poly([last[i-1],last[i],ring[i],ring[i-1]],c,[prev+shade]*2+[t+shade]*2,False,[.12,.87,.82,.15])
        last,prev=ring,t
    poly(ring,c,.91)
    if not hero: return
    # Moss cushions touch the facets. Small ivory marks cluster like lichen.
    for i in range(48):
        d=radial(i*2.4)*rnd(.03,.285)
        x,y=d.x+.34,d.y-.16
        q=center+V((x*r,y*r,h*(.996+.1*(x-.12))))
        rad=r*rnd(.04,.114)
        loft(q-Z*(.18*rad),rad,.82*rad,24+i%2,[(0,1,.18),(.67,.79,.71),(1,.34,.96)],5)
    for i in range(9):
        d=radial(i*2.4)*rnd(.025,.13)
        q=center+V(((d.x-.127)*r,(d.y+.014)*r,h*(1+.1*(d.x-.23))))
        bead(q,r*rnd(.018,.062),26,.36,5)
    for j in range(3):
        a=2.97+j*.78
        d,s=radial(a),radial(a+pi*.5)
        start=center+radial(3.92)*r*.96
        def stem(f): return start+d*(7*f)+Z*(12*f-3*f*f)
        tube([stem(0),stem(.55),stem(1)],.18,2,4)
        for l in range(5):
            v=.25+.14*l
            for sign in (-1,1):
                q=stem(v)
                e=q+s*sign*(2.9-1.85*v)+d*.72+Z*1.3
                poly([q,(q+e)*.5+d*.73,e,(q+e)*.5-d*.72],1 if l>2 else 0,[.26,.62,1,.52],True)

for k in range(3):
    stone((0,0,0),14,[15,10,12][k],k,8+k)
    export('Crag'+str(k))
    for j in range(4):
        stone((rnd(-7,7),rnd(-4,4),0),rnd(1.1,2.7),rnd(.95,1.82),(k+j)%3,5,False)
    export('Chips'+str(k))

# Interwoven warp and weft. Each band goes over and under alternate uprights.
def basket():
    def edge(t,z,offset=0):
        r=10.8+.31*z+offset
        return V((r*cos(t),.765*r*sin(t),z))
    loft((0,0,0),13.9,10.3,12,[(0,.76,.32),(.88,.96,.36),(1,1,.22)],28,.765)
    for j in range(22):
        a=tau*j/22
        tube([edge(a,z,.42) for z in (0,4,8,11)],.67,12+j%2,7,1.85,radial(a),.77)
    for i in range(5):
        z=1.45+i*2
        path=[edge(a,z,.56+(-1)**i*.73*cos(11*a)) for a in np.linspace(0,tau,133)]
        tube(path,1.02,13+i%2,8,.48,Z,.71+i*.036)
    for z in (1,11):
        tube([edge(a,z,1.) for a in np.linspace(0,tau,97)],1.27,14,10,.95,Z,.83)
        tube([edge(a,z+.99*sin(a*38),1.+.95*cos(a*38)) for a in np.linspace(0,tau,380)],.38,13,5,lum=.85)
    for side in (-1,1):
        tube([(14.45*side+side*sin(a)*1.76,5*cos(a),10.9+6.8*sin(a)) for a in np.linspace(0,pi,17)],1.03,14,9)
    for j,(x,y,z,r) in enumerate([(-7,-3,13,4.16),(0,-4,13,3.56),(-3,3,14,4.16),(4,3,14,3.42),(-9,3,12,3.2)]):
        pear=j in (1,3)
        prof=([(-1,.35,.1),(-.72,.89,.38),(-.18,1,.63),(.49,.73,.82),(1.33,.47,.88),(1.5,.19,.99)]
              if pear else [(-1,.22,.22),(-.63,.84,.4),(.23,1,.73),(.72,.84,.92),(.91,.47,.85),(.78,.13,.46)])
        loft((x,y,z),r,r,30 if pear else 28+j%2,prof,14)
        q=V((x,y,z+r*(1.42 if pear else .77)))
        tube([q,q+Z*1.4,q+V((.63,0,2.5))],.26,8,6)
        blade(q+Z*1.1,j*1.89,3.11,1.16,1.14,2)
    for j in range(2):
        start=V((5+j*3,-8,11.85))
        end=V((7.1+j*3,3.4-j*3,18.33))
        path=[start.lerp(end,t) for t in (0,.27,.64,.93,1)]
        tube(path,[.28,1.03,1.78,1.95,1.26],31,12,lum=[.53,.66,.85,.96,.8])
        for i in range(5): blade(end,i*2.4,rnd(2,4.4),rnd(4.1,7.7),.92,2+i%2)
    export('Produce')
basket()

# Twisted straw rope and arched, grain-bearing heads.
for j in range(31):
    a=tau*j/31
    d=radial(a)
    path=[d*r+Z*z for z,r in [(rnd(.1,.86),rnd(8.7,10.2)),(4,8.16),(13.5,4.6),(22,6.05),(25,7.5)]]
    tube(path,.96,32+j%3,6,lum=[.69,.88,.31,.8,.96])
loft((0,0,0),8.7,25,32,[(0,1,.36),(.53,.48,.38),(1,.79,.52)],18)
for j in range(26):
    a=j*2.4
    d=radial(a)
    side=Z.cross(d)
    f=sqrt((j+1)/26)
    start=Z*14+d*(f*4.6)
    base=Z*(30-f*6+rnd(-1.6,1.6))+d*f*8
    axis=(Z+f*d*rnd(.16,1.11)).normalized()
    tube([start,start.lerp(base,.6)-d,base,base+axis*9.5],[.41,.49,.45,.14],33,6)
    for k in range(6):
        p=base+axis*k*1.34
        s=side if k%2 else axis.cross(side).normalized()
        for sign in [-1,1]:
            tube([p,p+axis*1.52+s*sign*.97,p+axis*3.28+s*sign*1.4],[.22,.88,.055],33+(j+k)%2,6,lum=[.32,.84,1])
    tube([base+axis*8,base+axis*12],[.38,.025],34,4)
    if j>14: blade(start+Z*1.64,a,6,rnd(6,12),1.17,32+j%2)
for i in range(3):
    for sign in (-1,1):
        tube([radial(a)*(5.95+sign*.39*cos(a*16))+Z*(11.9+i*1.85+sign*.39*sin(a*16)) for a in np.linspace(0,tau,157)],.63,35,7,lum=.92)
bead((0,-6.16,13.4),1.61,35)
for sign in (-1,1):
    tube([(0,-6,13.4),(1.3*sign,-7,12.6),(2.4*sign,-8,9.9),(1.9*sign,-9,8)],.72,35)
export('Sheaf')

# Stump, forged strap and rivets. The cap has a square hardy hole.
loft((0,0,0),13.6,15,40,[(0,1,.45),(.88,.88,.7),(1,.855,.93)],24)
for j in range(18):
    a=tau*j/18
    d=radial(a)
    tube([d*12.9,d*11.4+Z*6,d*10.9+Z*14.42],[2.93,2.35,2.18],40+j%2,8,.68,Z.cross(d),rnd(.54,.91))
loft((0,0,14),12.33,1.4,42,[(0,1,.49),(.79,.99,.78),(1,.94,.93)],28)
for i in range(4):
    tube([radial(a)*((i+1)*2.53+.4*sin(a*3))+Z*15.39 for a in np.linspace(0,tau,41)],.086,43,4)
loft((0,0,9),13.27,3.74,36,[(0,.97,.39),(.08,1,.76),(.91,1,.69),(1,.96,1)],28)
for j in range(12):
    bead(radial(tau*j/12)*13.16+Z*10.91,.8,38,1,8)
def rect(x,y,w,d,z,b):
    return [V((x+a,y+l,z)) for a,l in [(-w+b,-d),(w-b,-d),(w,-d+b),(w,d-b),(w-b,d),(-w+b,d),(-w,d-b),(-w,-d+b)]]
def forge(levels,c):
    for j,(x,z,w,d,b,t) in enumerate(levels):
        ring=rect(x,0,w,d,z,b)
        if not j: poly(ring[::-1],c,t)
        else: bridge(old,ring,c,prev,t,False)
        old,prev=ring,t
    return ring
top=forge([(0,15.4,10.4,7,.88,.29),(0,16.9,10.4,7,.86,.87),(0,17.3,10,6.6,.85,.71),
           (0,18.7,8,5.5,.65,.45),(0,20.5,6.34,4.8,.57,.34),(0,22.3,5.9,4.2,.56,.28),
           (0,24.6,6.5,4,.5,.36),(0,26,8,4.3,.49,.51),(1.4,28.4,13.5,5.52,.65,.38),
           (1.4,28.79,13.5,5.69,.66,.93),(1.4,32.48,13.5,5.69,.66,.68),(1.4,32.93,13.11,5.32,.51,1)],37)
inside=rect(9.93,0,1.59,1.59,32.93,.09)
bridge(top,inside,37,.85,.8,False)
low=rect(9.93,0,1.51,1.51,29.8,.09)
bridge(inside,low,39,.4,.01,False)
poly(low,39,.08)
tube([(-11.8,0,28.6),(-14,0,28.85),(-19,0,29.7),(-24.5,0,31),(-26,0,31.5)],
     [4,4.17,3.1,1.06,.4],37,14,1.29,Z,[.43,.83,.65,.8,1])
# The hammer rests diagonally on the right of the base.
tube([(16,-10,2.6),(15.7,-10,5),(11,-6.5,19.1),(10.8,-6,19.6)],
     [1.45,1.23,1.2,1.01],41,10,lum=[.43,.54,.91,.85])
for j,(x,s,t) in enumerate([(10.5,1.96,.99),(11,2.39,.78),(14.5,2.17,.57),(20,2.35,.56),(21,1.81,.97)]):
    ring=[V((x,-10+y,2.42+z)) for y,z,_ in rect(0,0,s,s,0,.48)]
    if not j: poly(ring[::-1],38,t)
    else: bridge(old,ring,38,prev,t,False)
    old,prev=ring,t
poly(ring,38,.95)
export('Anvil')
(out/'models.json').write_text(json.dumps(models,indent=2))
bpy.ops.wm.save_as_mainfile(filepath=str(out/'Atelier.blend'))
print('TRIANGLES',models,flush=True)
