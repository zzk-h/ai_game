"""Build the four Timber buildings and detachable furnishings. Units: cm, front: -Y."""
from pathlib import Path
from mathutils import Vector as V, Matrix as M
from math import pi, sin, cos, tau, atan2, hypot, sqrt
import bpy, bmesh, numpy as np, random
from functools import lru_cache
from contextlib import contextmanager
out=Path(__file__).resolve().parents[2]/'Saved/Terrain/Timber'
out.mkdir(exist_ok=True,parents=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
rng=random.Random(957)
choice=rng.choice
colors="""592D1D 784121 96532A A76130 BD7337 CF8941 E6A555 43271D
A43524 B64027 C9492B D75734 E36C3A AA3426 D34E2E 80291C
927762 B19377 B8A286 CDB698 DBC7AC 796557 F6DFAB FFEBC6
294D35 4A743D 729549 6B994F FFE9B6 283039 554841 231C1B
FFB027 FFE369 EFA02D FFD261 163451 21496E 365D88 251B18
66913D 91BB32 FFFCDE FFC210 C02A13 FF5533 F6941E 963F1B
E29E4D A25C2D 873923 725239 773721 E6C17B FECD65 F6AD47
A5421B 7C301D D99544 E4B565 D17A22 EC952E CDB175 645244""".split()
n=256
v,u=np.mgrid[:n,:n]/(n-1)
rs=np.random.default_rng(82)
def noise(k):
    grid=rs.uniform(-1,1,(k+1,k+1))
    xx=u*(k-.001); yy=v*(k-.001)
    i,j=xx.astype(int),yy.astype(int)
    a,b=xx-i,yy-j
    return (1-b)*((1-a)*grid[j,i]+a*grid[j,i+1])+b*((1-a)*grid[j+1,i]+a*grid[j+1,i+1])
base=np.ones((8*n,8*n,4),'f')
mix=base.copy()
for i,h in enumerate(colors):
    tint=np.array(list(bytes.fromhex(h)))/255
    p=noise(5); q=noise(20); r=noise(83)
    t=1+.05*p+.026*q+.018*r+.011*rs.standard_normal(v.shape)+.095*(v-.5)
    if i<16 or 48<=i<=52:
        w=v+.027*np.sin(u*6+v*8)+.012*p+.002*q
        t+=.041*np.sin(w*121)+.024*np.sin(w*242)-.103*np.exp(-np.square(np.sin(w*32)*7))
        t+=.061*np.cos(w*28)
        if i>=8 and i<16: t+=.14*(v-.52)
    elif i in range(16,24):
        t+=.068*p+.038*r+.03*q
    elif i in [32,33]: t+=.3*(1-v)
    t-=.085*np.exp(-np.minimum.reduce([u,v,1-u,1-v])*14)
    sl=np.s_[i//8*n:i//8*n+n,i%8*n:i%8*n+n,:3]
    base[sl]=np.clip(t[:,:,None]*tint,0,1)
    metal=i in (29,30,34,35)
    mix[sl]=[.39 if metal else .72 if i<16 else .86,.54 if metal else 0,.94 if i in (32,33) else .025]
def image(name,pixels,data):
    im=bpy.data.images.new(name,width=8*n,height=8*n,alpha=False,is_data=data)
    im.pixels.foreach_set(pixels.ravel())
    im.filepath_raw=str(out/(name+'.png'))
    im.file_format='PNG'
    im.save()
    im.pack()
    return im
mat=bpy.data.materials.new('Timber')
mat.use_nodes=True
nt=mat.node_tree
shader=nt.nodes.get('Principled BSDF')
for name,a,is_data in [('TimberColor',base,False),('TimberFinish',mix,True)]:
    tex=nt.nodes.new('ShaderNodeTexImage')
    tex.image=image(name,a,is_data)
    tex.location=(-800,-360 if is_data else 0)
    if not is_data:
        for ip in ('Base Color','Emission Color'): nt.links.new(tex.outputs[0],shader.inputs[ip])
    else:
        split=nt.nodes.new('ShaderNodeSeparateColor')
        split.location=(-470,-320)
        nt.links.new(tex.outputs[0],split.inputs[0])
        for j,ip in enumerate(('Roughness','Metallic','Emission Strength')): nt.links.new(split.outputs[j],shader.inputs[ip])
space=M.Identity(4)
@contextmanager
def frame(p,a=0,axis='Z',scale=1):
    global space
    old=space
    space=old@M.Translation(V(p))@M.Rotation(a,4,axis)@M.Scale(scale,4)
    try: yield
    finally: space=old
def begin():
    global pts,faces,uv
    pts=[]; faces=[]; uv=[]
def part(vertices,polys,c):
    offset=len(pts)
    pts.extend((space@V(p))*.01 for p in vertices)
    a=np.array(vertices)
    d=np.ptp(a,axis=0)
    q=(a-a.min(axis=0))/np.maximum(d,.0001)
    for f in polys:
        faces.append(tuple(offset+j for j in f))
        spans=np.ptp(q[list(f)],axis=0)*np.sqrt(d)
        x,y=sorted(range(3),key=lambda k:spans[k],reverse=True)[:2]
        if c in (32,33) and x==2: x,y=y,x
        uv.extend(((c%8+.062+.876*q[j,x])/8,(c//8+.062+.876*q[j,y])/8) for j in f)
@lru_cache(None)
def block(w,d,h,b):
    bm=bmesh.new()
    bmesh.ops.create_cube(bm,size=1)
    bmesh.ops.scale(bm,vec=V((w,d,h)),verts=list(bm.verts))
    if b: bmesh.ops.bevel(bm,geom=list(bm.edges),offset=min(b,.39*min(w,d,h)),segments=1,affect='EDGES')
    bm.verts.index_update()
    ans=[v.co.to_tuple() for v in bm.verts],[[v.index for v in f.verts] for f in bm.faces]
    bm.free()
    return ans
def box(x,y,z,w,d,h,c,b=.48):
    assert min(w,d,h)>0
    verts,fs=block(w,d,h,b)
    part([(x+i,y+j,z+k) for i,j,k in verts],fs,c)
def beam(x,y,z,X,Z,w,d,c,b=.38):
    with frame(((x+X)/2,y,(z+Z)/2),-atan2(Z-z,X-x),'Y'):
        box(0,0,0,hypot(X-x,Z-z),d,w,c,b)
def prism(path,y,d,c):
    # CCW polygon in the XZ plane
    n=len(path)
    path=list(path)
    if sum(x*Z-z*X for (x,z),(X,Z) in zip(path,path[1:]+path[:1]))<0: path.reverse()
    fs=[list(range(n)),list(reversed(range(n,2*n)))]
    fs.extend([j,j+n,(j+1)%n+n,(j+1)%n] for j in range(n))
    part([(x,Y,z) for Y in (y-d*.5,y+d*.5) for x,z in path],fs,c)
def lathe(x,y,z,rings,c,n=10):
    pts=[(x+r*cos(i*tau/n),y+r*sin(i*tau/n),z+h) for r,h in rings for i in range(n)]
    fs=[list(range(n))[::-1],list(range(len(pts)-n,len(pts)))]
    for j in range(0,len(pts)-n,n):
        fs.extend([j+i,j+(i+1)%n,j+(i+1)%n+n,j+i+n] for i in range(n))
    part(pts,fs,c)
def orb(x,y,z,r,c,n=7):
    lathe(x,y,z,[(.39*r,-.95*r),(.86*r,-.55*r),(r,.04*r),(.79*r,.63*r),(.29*r,.96*r)],c,n)
def arc(x,y,z,r,w,d,c,a=0,b=pi,n=12):
    for i in range(n):
        t=a+(b-a)*i/n; s=t+(b-a)/n
        beam(x+r*cos(t),y,z+r*sin(t),x+r*cos(s),z+r*sin(s),w,d,c,.04)
def done(name,index):
    me=bpy.data.meshes.new(name)
    me.from_pydata(pts,[],faces)
    me.update()
    me.uv_layers.new(name='Pigment').data.foreach_set('uv',np.array(uv,'f').ravel())
    me.materials.append(mat)
    ob=bpy.data.objects.new(name,me)
    bpy.context.collection.objects.link(ob)
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active=ob
    bpy.ops.export_scene.gltf(filepath=str(out/(name+'.glb')),export_format='GLB',use_selection=True,export_yup=True,export_materials='NONE',export_texcoords=True,export_normals=True)
    ob.location=(index%2*2.24,-(index//2)*2.25,0)
    print(name,len(me.loop_triangles),flush=True)
stone=[17,18,18,19,20]
wood=[2,3,4,3]
red=[8,9,10,10,11,13,14]
def basewall(w,d,h,rows=3):
    box(0,0,h/2-1,w-1,d-1,h+1,21,0)
    for j in range(rows):
        ht=h/rows
        for k in range(4):
            l,depth=(w,d) if k%2==0 else (d-9,w)
            with frame((0,0,0),k*pi/2):
                count=max(2,round(l/14))
                step=l/count
                edges=[-l/2]+[-l/2+i*step+(.22 if j%2 else -.22)*step for i in range(1,count)]+[l/2]
                for a,b in zip(edges,edges[1:]):
                    box((a+b)/2,-depth/2+2.25,(j+.5)*ht,b-a,4.6,ht,choice(stone),.62)
def steps(x,y,h,w,count):
    for j in range(count):
        t=(count-j)*h/count
        dep=h/count*1.54
        for s in [-1,1]:
            box(x+s*w/4,y-dep*(j+.5),t/2-.4,w/2,dep+.1,t+1,choice([18,19,20]),.68)
def walls(w,d,z,h):
    box(0,0,(z+h)/2,w,d,h-z,22,.32)
    for x in [-1,1]:
        for y in [-1,1]:
            box(x*(w/2-1.5),y*(d/2-1.5),(z+h)/2,6,6,h-z+1,choice(wood),.72)
        for top in (z+1,h-2):
            box(0,x*d/2,top,w+3,3.6,4.5,2)
            box(x*w/2,0,top,3.6,d+3,4.5,2)
        with frame((x*w/2,0,0),x*pi/2):
            for s in [-1,1]:
                beam(s*(d/2-3),-1,h-16,s*(d/2-15),h-3,3.5,2.9,3)
def gable(w,d,z,rise,rows,n,trim=5):
    r=w/2
    slope=rise/r
    peak=z+rise
    prism([(-r,z-.35),(r,z-.35),(0,peak)],0,d,23)
    for s in [-1,1]:
        y=s*(d/2+1)
        box(0,y,z-.5,w+4,3,trim,2)
        for k in [-1,1]:
            box(k*r*.44,y,z+rise*.26,trim*.78,2.65,rise*.52,3)
    length=hypot(r+trim,rise+trim*slope)
    depth=d+2*trim
    for s in [-1,1]:
        with frame((0,0,peak),s*atan2(rise,r),'Y'):
            box(s*length/2,0,0,length,depth,trim*.86,1)
            for y in [-1,1]:
                box(s*length/2,y*depth/2,trim*.37,length+1,trim*.96,trim*1.37,4,trim*.17)
            step=length/rows
            for j in range(rows):
                pitch=depth/n
                edges=[-depth/2]+[-depth/2+(i+(.31 if j%2 else -.12))*pitch for i in range(1,n)]+[depth/2]
                for a,b in zip(edges,edges[1:]):
                    with frame((s*(j+.51)*step,(a+b)/2,trim*.59),-s*.102,'Y'):
                        box(0,0,0,step*1.11,b-a-.05,trim*.59,choice(red),trim*.145)
    for j in range(n+1):
        box(0,depth*((j+.5)/(n+1)-.5),peak+trim*.85,trim*1.88,depth/(n+1),trim*1.02,choice([10,11,14]),trim*.29)
    for s in [-1,1]:
        box(0,s*(depth/2+1.2),peak+trim*.68,trim*2.04,trim*1.1,trim*1.28,5,trim*.29)
def chimney(x,y,z,height,w):
    with frame((x,y,z)):
        basewall(w,w,height,round(height/5.4))
        box(0,0,height,w+3,w+3,4.6,19,.85)
        box(0,0,height+2.31,w-3,w-3,.25,31,0)
def arch(r,h,y,d,c):
    prism([(-r,0),(r,0)]+[(r*cos(i*pi/16),h+r*sin(i*pi/16)) for i in range(17)],y,d,c)
def window(x,y,z,r=6,h=7,bars=False):
    with frame((x,y,z)):
        arch(r+1.3,h,-.8,2,1 if not bars else 16)
        arch(r,h,-1.49,1,32)
        for s in [-1,1]:
            box(s*(r+.75),-1.58,h*.5,1.7,1.7,h,3 if not bars else 18)
        arc(0,-1.75,h,r+.65,1.8,1.5,3 if not bars else 18)
        box(0,-2.1,h,r*2,1,1.35,1)
        for k in ([-.6,0,.6] if bars else [0]):
            box(k*r,-2.17,(h+r)*.5,1.23,1.13,h+r,29 if bars else 2)
        box(0,-1.9,0,r*2+5,4,2.8,19 if bars else 4)
def ring(x,y,z,r):
    orb(x,y,z+r*.96,.74*r,30)
    arc(x,y-r*.46,z,r,r*.46,r*.5,29,0,tau,12)
def door(x,y,z,r,h,fort=False,shop=False):
    with frame((x,y,z)):
        arch(r+1,h,-.88,2.1,39)
        w=4.8 if fort else 3.65
        for s in [-1,1]:
            n=4 if fort else 1
            for i in range(n):
                box(s*(r+w/2),-2,(i+.5)*h/n,w,5,h/n,choice(stone) if fort else 3)
        n=9 if fort else 5
        for i in range(n):
            a=pi*i/n+.008; b=pi*(i+1)/n-.008
            R=r+w+(.96 if i==n//2 else 0)
            prism([(q*cos(t),h+q*sin(t)) for q,t in [(r,a),(R,a),(R,b),(r,b)]],-2,5,choice(stone) if fort else choice(wood))
        if shop:
            for i in range(3):
                box(0,-2,7+i*11,r*1.81,3,1.4,2)
                for j in [-1,0,1]:
                    lathe(j*7,-2.7,7.6+i*11,[(2,0),(2.7,3),(1.6,4),(1.6,5)],choice([51,4,50,16]))
        count=8 if fort else 6
        with frame((r,-3,0),1.29 if shop else 0):
            for i in range(count):
                px=((i+.5)*2/count-1)*r
                t=h+sqrt(r*r-px*px)
                if shop: t=h+sqrt(max(0,r*r-(abs(px)+r/count)**2))
                box(px-r,-.1,t/2,r*2/count-.06,1.7,t,choice(wood),.26)
            for s in ([-1,1] if fort else [1]):
                for Z in [h*.22,h*.85]:
                    box(s*r*.57-r,-1.26,Z,r*.82,1.32,2.2,29,.24)
                    for k in [.29,.84]: orb(k*s*r-r,-2,Z,.47,30,5)
                ring(s*2.45-r if fort else -r*1.52,-2.1,h*.54,1.57 if fort else 1.36)
def pot(x,y,z,r):
    lathe(x,y,z,[(.62*r,0),(.98*r,.95*r),(.9*r,1.26*r),(1.09*r,1.42*r),(.99*r,1.59*r)],56)
    lathe(x,y,z,[(.82*r,1.58*r),(.82*r,1.62*r)],7)
    flowers(x,y,z+1.6*r,r*1.6)
def flowers(x,y,z,w):
    for i in range(11):
        a=i*2.4
        X=x+w*.44*cos(a); Y=y+1.65*sin(a)
        with frame((X,Y,z+1),a):
            with frame((0,0,0),rng.uniform(-.9,.8),'Y'):
                lathe(0,0,0,[(.17,-2),(1.46,.1),(.22,3.7)],choice([25,40,41]),5)
        if i%2: continue
        with frame((X,Y-1,z+rng.uniform(2,4.1)),rng.uniform(-.9,-.16),'X'):
            c=42 if i%3 else 43
            for j in range(5):
                orb(cos(tau*j/5),-.05,sin(tau*j/5),.78,c,5)
            orb(0,-.48,0,.76,43,6)
def planter(x,y,z,w):
    box(x,y,z,w,5.3,4.7,3)
    box(x,y,z+1.8,w+1,5.9,1.5,5)
    flowers(x,y,z+2.3,w)
def lamp(x,y,z,s=1):
    with frame((x,y,z),0,'Z',s):
        box(0,0,5,2.5,3,6,29)
        box(0,-3.2,7,1.4,8,1.36,29)
        lathe(0,-6,0,[(2,-5),(3.6,-4),(3.5,-3)],29,6)
        lathe(0,-6,0,[(2.7,-3),(3.6,3.4)],33,6)
        for i in range(6):
            with frame((0,-6,0),tau*i/6):
                beam(2.7,0,-3.4,3.8,3.6,.59,.59,29,.1)
        lathe(0,-6,0,[(4.7,3.3),(4.7,4),(1.1,6.6),(.75,7)],29,6)
        orb(0,-6,-5,1,34)
def star(x,y,z,r):
    p=[(x+sin(i*pi/5)*r*(.47 if i%2 else 1),z+cos(i*pi/5)*r*(.47 if i%2 else 1)) for i in range(10)]
    prism(p,y,1,34)
    part([(X,y-.5,Z) for X,Z in p]+[(x,y-r*.35,z)],[[10,(i+1)%10,i] for i in range(10)],35)
def sides(w,z,r=6,fort=False):
    for a in [-1,1]:
        with frame((a*w/2,0,0),a*pi/2):
            window(0,0,z,r,r*1.04,fort)
    with frame((0,0,0),pi):
        for k in [-1,1]: window(k*w*.21,-back,z,r,r*1.04,fort)
def cottage():
    global back
    back=30
    begin()
    basewall(70,64,12,2)
    walls(66,60,12,49)
    gable(66,60,49,28,4,6)
    chimney(-21,14,52,32,11)
    steps(14,-31,12,26,3)
    door(14,-30,12,9,17)
    window(-14,-30,24,5.8,7)
    sides(66,24)
    for s in [-1,1]:
        with frame((0,-s*30,0),0 if s==1 else pi):
            with frame((0,-1.1,59),pi/2,'X'):
                lathe(0,0,0,[(5,-.2),(5,1)],7,16)
            arc(0,-2.25,59,4.8,1.5,1.7,4,0,tau,18)
            box(0,-2.4,59,8,1,1,3)
            box(0,-2.4,59,1,1,8,3)
        x=-14+s*10.35
        box(x,-31.25,30,5.7,2,13.6,25)
        for z in [25.7,34]: box(x,-32.4,z,5.9,1,1.33,24)
    done('Cottage',0)
    begin()
    planter(-14,-34,21,16)
    pot(-28,-36,.1,4.6)
    pot(-20,-38,.1,3.1)
    done('CottageGarden',0)
def balcony():
    global back
    back=33
    begin()
    basewall(82,70,16)
    walls(78,66,16,84)
    door(15,-33,16,9.7,16)
    steps(15,-34,16,28,4)
    for s in [-1,1]:
        box(0,s*33,49,83,5,7,2)
        box(s*39,0,49,5,69,7,3)
        beam(s*35,-34,65,s*24,82,3.4,3,3)
        window(s*15,-33,59,6,7)
        box(0,s*33,66,4,3,32,3)
    window(-15,-33,25,6,7)
    sides(78,25)
    sides(78,59)
    box(0,-38,49,63,15,3.7,4)
    for x in range(-30,31,6):
        box(x,-44,54,2.7,2.7,10,3)
        if x%12==0: beam(x,-35,42,x,48,3,4,2)
    box(0,-44,59,64,4,2.75,4)
    for s in [-1,1]: box(s*30,-39,59,3.7,11,2.75,3)
    with frame((0,0,0),pi/2): gable(66,78,84,26,4,8)
    chimney(-27,14,93,22,11)
    with frame((0,-23,0)):
        box(0,0,93,24,20,16,23)
        for x in (-11,11): box(x,-10,93,2.7,3,16,3)
        window(0,-10,90,4.5,4.9)
        gable(24,20,101,8,2,3,3)
    done('BalconyHouse',1)
    begin()
    for s in [-1,1]: planter(s*16,-45,56,13.5)
    done('BalconyFlowers',1)
def shop_sign():
    box(69,-68,81,4,7,32,1)
    box(86,-71,95,43,2.85,2.8,29)
    beam(69,-71,79,83,95,2.4,2.4,29)
    for x in (68,105): arc(x,-71,98.5,3.8,1.83,2,29,-pi*.5,pi*1.16)
    for x in (82,96):
        box(x,-71,90,1.3,1.6,9,29)
        ring(x,-71,89.5,1.8)
    for d,w,h,c in [(0,16,12,5),(1.1,14.5,10.6,1),(1.9,13.7,9.8,3)]:
        path=[(89+x,75+z) for x,z in [(-w+3,-h),(w-3,-h),(w,-h+3),(w,h-3),(w-3,h),(-w+3,h),(-w,h-3),(-w,-h+3)]]
        prism(path,-71-d,2.3,c)
    arc(89,-75,76,4,1.5,1.6,35)
    prism([(81,76),(97,76),(94.6,69),(83.4,69)],-75,2,34)
    for z in [72,76]:box(89,-76.1,z,17 if z==76 else 13,1.55,1.42,35)
    for x in [-1,0,1]:beam(89+4*x,-76.2,69,89+5*x,76,1.22,1.3,35)
def trade():
    global back
    back=59
    begin()
    basewall(148,122,18)
    walls(144,118,18,86)
    # A broad shop roof with a forward projecting cross gable over the till.
    with frame((0,0,0),pi/2): gable(118,144,86,43,5,10,7)
    chimney(-50,11,109,28,15)
    with frame((19,-34,0)):
        box(0,0,98,72,52,24,22)
        gable(72,52,108,22,3,5,5)
        with frame((0,-27,0)):
            box(0,0,108,72,5,6,2)
            prism([(15*cos(t*pi/18),91+15*sin(t*pi/18)) for t in range(19)],-2,2,32)
            arc(0,-3.2,91,15,2.8,3,3)
            for a in [pi/4,pi/2,3*pi/4]: beam(0,-4,91,15*cos(a),91+15*sin(a),2,2,2)
            box(0,-4,91,37,5,3.4,4)
            for x in [-26,26]: box(x,-1,97,4,3,19,3)
    sides(144,37,11)
    steps(28,-60,18,44,3)
    door(28,-59,18,16,32,shop=True)
    box(-28,-59.8,45,70,2.2,43,39)
    for x in (-63,7):
        box(x,-62,45,4.6,4.6,51,3)
        with frame((x,-61,0),pi/2):beam(0,0,48,-20,65,3.2,3,3)
    box(-28,-68,27,75,21,5,4)
    for x in [-55,-28,-1]:box(x,-71,13,5,5,25,2)
    for i in range(7):
        x=-28+(i-3)*10.7
        c=27 if i%2==0 else 28
        with frame((x,-73.25,70),.42,'X'):
            box(0,0,0,10.73,32,1.66,c,.48)
        prism([(x+5.32*cos(j*pi/12),60-5.3*sin(j*pi/12)) for j in range(13)]+[(x-5.32,64),(x+5.32,64)],-87.5,1.46,c)
    done('Grocer',2)
    begin()
    shop_sign()
    lamp(57,-61,57,1.48)
    for i,x in enumerate([-51,-28,-5]):
        box(x,-69,31,20,13,3,4)
        for j in range(2):
            for s in [-1,1]:
                box(x,-69+6*s,32+j*2.2,20,1.3,1.9,5)
                box(x+9*s,-69,32+j*2.2,1.6,12,1.9,4)
        for j in range(6):
            X=x+(j%3-1)*5.3; Y=-72+j//3*5.1
            if i==0:
                orb(X,Y,36+j//3*2,2.95,choice([44,45]))
                box(X,Y,39+j//3*2,.7,.7,2,1)
            elif i==1:
                lathe(X,Y,34+j//3*2,[(2,0),(3,2),(2.3,4.4),(.95,6.3),(.68,7)],43,8)
            else:
                with frame((X,Y,34+j//3*2),-.41,'X'):
                    lathe(0,0,0,[(1.2,-2),(2.25,5),(1.8,6)],46,7)
                    for k in [-1,0,1]:beam(0,0,5,k*2,10,1.48,1.6,40)
    pot(0,-84,0,6)
    done('GrocerGoods',2)
def flag(x,y,z):
    with frame((x,y,z)):
        box(0,-1,0,17,2.5,2.4,34)
        for k in [-1,1]: orb(k*8.5,-1,0,1.5,35)
        for w,d,c in [(7,0,34),(6,-.53,36)]:
            prism([(-w,0),(w,0),(w,-w*2.95),(0,-w*2.95-5),(-w,-w*2.95)],-2+d,1,c)
        star(0,-3.55,-10,4.5)
def tower():
    with frame((-38,-27,0)):
        basewall(32,32,18)
        with frame((0,0,18)): basewall(28,28,58,8)
        box(0,0,77,34,34,6,19,.72)
        for k in range(4):
            with frame((0,0,0),k*pi/2):
                box(12,-12,89,4,4,22,3)
                box(0,-12,84,24,3,2.6,4)
                for x in [-7,0,7]:box(x,-12,81,2.1,2,4,2)
                box(0,-13,98,31,4,4,2)
                prism([(-21,98),(21,98),(0,114)],0,1,1)
                for j in range(3):
                    b=21-7*j; a=b-7
                    for i in range(4-j):
                        x1=i*2/(4-j)-1;x2=(i+1)*2/(4-j)-1
                        p=[(x1*b,-b,98+5.35*j),(x2*b,-b,98+5.35*j),(x2*a,-a,104+5.35*j),(x1*a,-a,104+5.35*j)]
                        if a==0:p.pop()
                        m=len(p)
                        part(p+[(x,y,z-2.3) for x,y,z in p],[list(range(m)),list(range(2*m-1,m-1,-1))]+[[t,t+m,(t+1)%m+m,(t+1)%m] for t in range(m)],choice(red))
                with frame((0,0,0),-pi/4):beam(30,0,98,0,115,3,3,11)
        lathe(0,0,114,[(4,0),(4,1),(1.4,3)],30)
def guard():
    global back
    back=34
    begin()
    with frame((10,0,0)):
        basewall(75,72,15)
        walls(71,68,15,57)
        gable(71,68,57,21,4,6,5)
        sides(71,26,7.4,True)
        steps(0,-35,15,39,3)
        door(0,-34,15,13.5,21,True)
    tower()
    done('WatchHouse',3)
    begin()
    flag(-38,-41,67)
    with frame((46,-18,0),pi/2):flag(0,0,51)
    for x in [-12,32]:lamp(x,-35,39)
    with frame((10,-41,61)):
        for y,s,c in [(0,1,34),(-1.2,.87,36)]:
            prism([(s*x,s*z) for x,z in [(0,13),(-12,9),(-11,-2),(-8,-7),(0,-13),(8,-7),(11,-2),(12,9)]],y,2.35,c)
        star(0,-3,1,6.9)
    done('WatchInsignia',3)
cottage()
balcony()
trade()
guard()
# Street props use the same atlas and bevel sizes as the grocer's timber frame.
def freight():
    begin()
    box(0,0,12.2,26,26,23,7)
    for i in range(4):
        with frame((0,0,0),i*pi/2):
            for j in range(4):
                box(0,-12.95,3.65+j*5.64,26.25,1.78,5.59,choice([2,3,3,4]),.31)
            box(13.15,-13.15,12.5,3.8,3.8,25,5,.48)
            for z in (2.05,22.95):
                box(0,-13.28,z,24,3.2,3.75,4,.44)
                for s in [-1,1]:
                    orb(s*13.1,-15.1,z,.72,29)
            beam(-10,-14,4,10,21,3.45,1.76,5)
            for j in (-1,1): orb(9.2*j,-14.94,12.5+7.9*j,.59,29)
    for i in range(5):box((i-2)*4.77,0,23.8,4.68,23.66,1.95,choice(wood),.29)
    done('PineCrate',4)
def tray():
    box(0,0,.65,23,18,1.3,3)
    for s in (-1,1):
        for z in (2.3,5.6):
            box(0,s*8.64,z,23.8,1.62,2.97,5 if z>3 else 4,.24)
            box(s*11.2,0,z,1.42,16.2,2.97,4 if z>3 else 3,.22)
        for j in (-1,1):
            box(9.51*s,7.11*j,4,2.2,2.17,7.25,4)
            for z in [2,5.8]:orb(9.5*s,9.46*j,z,.45,30,6)
        box(s*11.2,0,7,1.9,8,1.27,5,.21)
def wares():
    begin()
    tray()
    for i in range(9):
        x=(i%3-1)*6.35
        y=(i//3-1)*5.16
        z=rng.uniform(5.65,6.9)+(i==4)*1.47
        with frame((x,y,z),rng.uniform(0,tau)):
            lathe(0,0,0,[(1.1,-2.74),(2.4,-1.65),(3.05,.42),(2.75,1.9),(1.51,2.72),(.41,2.35)],choice([44,44,45]),9)
            beam(0,0,2,.49,3.9,.56,.57,1)
            if i%2==0:
                with frame((.25,0,3.06),-1.05,'Y'):
                    lathe(0,0,0,[(.14,0),(.95,1.56),(.1,3.19)],41,5)
    done('AppleTray',4)
    begin()
    tray()
    for j,(y,z,c) in enumerate([(-3.77,5.4,53),(3.77,5.4,23),(0,11.66,28)]):
        with frame((0,y,z),pi/2,'Y'):
            lathe(0,0,0,[(3.14,-9.85),(3.69,-9.48),(3.69,9.48),(3.14,9.85)],c,14)
            for s in (-1,1):
                lathe(0,0,0,[(3.73,s*5-.83),(3.89,s*5-.61),(3.89,s*5+.61),(3.73,s*5+.83)],3 if j!=1 else 25,14)
                for k in range(3):
                    r=2.5-k*.89
                    offset=s*(9.95+k*.13)
                    lathe(0,0,0,[(r,offset-.13),(r,offset+.13)],4 if k!=1 else 53,12)
    done('LinenTray',5)
def cooper():
    begin()
    lathe(0,0,0,[(9,0),(11.07,7),(11.65,14),(11.07,21),(9,28)],7,16)
    for k in range(16):
        with frame((0,0,0),tau*k/16):
            # Curved staves on the outside, a recessed top inside the stave lip.
            p=[(r*cos(a),r*sin(a),z) for z,r in [(0,9.74),(7,11.71),(14,12.3),(21,11.71),(28.7,9.74),(28.7,8.74),(27,8.74)] for a in [-.191,.191]]
            part(p,[[i,i+1,i+3,i+2] for i in range(0,len(p)-2,2)],choice([2,3,4,3]))
            if k%2==0:
                for z in (5,23):orb(11.95,0,z,.59,30)
    for s in [-1,1]:
        z=14+9*s
        lathe(0,0,z,[(11.58+s*.35,-1.5),(12+s*.32,-1.21),(12-s*.32,1.21),(11.58-s*.35,1.5)],29,16)
    for j in range(-2,3):
        box(j*3.47,0,28.03,3.42,2*sqrt(8.9**2-(abs(j)*3.47+.39)**2),.89,choice(wood),.18)
    lathe(3,-2,28.43,[(1.23,0),(1.16,.67)],5)
    done('OakCask',6)
def pennant():
    begin()
    lathe(0,0,0,[(2.3,0),(2.3,3),(1.2,4),(1.04,43)],3)
    orb(0,0,44,1.69,34)
    for z in (5,27,41):lathe(0,0,z,[(1.44,-.81),(1.44,.81)],30)
    for j in range(6):
        x=j*2.55+.82
        def edge(t):return 33.75+.69*sin(.41*t)
        def p(t,s):return (t,edge(t)+(7-.25*t-(max(0,t-10)*.59))*s)
        prism([p(x,1),p(x,-1),p(x+2.57,-1),p(x+2.57,1)],.7*sin(.36*x),1.04,9 if j!=5 else 5)
    star(6,-.56,34,2.97)
    done('MarketPennant',7)
freight()
wares()
cooper()
pennant()
bpy.data.objects['AppleTray'].location.z=.25
bpy.ops.wm.save_as_mainfile(filepath=str(out/'Timber.blend'))
