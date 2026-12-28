"""Miniature water plants, notched pads and eroded shoreline rocks. Reuse Atelier dye tiles."""
import bpy, math, random
from mathutils import Vector as V
from math import pi, tau, sin, cos
from pathlib import Path
root=Path(__file__).resolve().parents[2]
out=root/'Saved/Terrain/Breeze'
bpy.ops.wm.read_factory_settings(use_empty=True)
r=random.Random(460)
Z=V((0,0,1))
def ray(a): return V((cos(a),sin(a),0))
P,F,uv=[],[],[]
def pt(v,c,h):
    P.append(tuple(v*.01))
    uv.append(((c%8+.51+.35*sin(v.x*.08+v.y*.09))/8,(c//8+.1+.8*min(1,max(0,h)))/8))
    return len(P)-1
def join(a,b,loop=True):
    for i in range(len(a) if loop else len(a)-1):
        k=(i+1)%len(a)
        F.append((a[i],a[k],b[k],b[i]))
def stem(p,d,rows,c,n=7):
    q=Z.cross(d).normalized() if abs(d.normalized().z)<.999 else V((1,0,0))
    s=d.normalized().cross(q)
    for i,(t,radius,l) in enumerate(rows):
        new=[pt(p+d*t+radius*(q*cos(a*tau/n)+s*sin(a*tau/n)),c,l) for a in range(n)]
        if not i:F.append(tuple(new[::-1]))
        else:join(prev,new)
        prev=new
    F.append(tuple(new))
def export(name):
    me=bpy.data.meshes.new(name)
    me.from_pydata(P,[],F)
    me.update()
    a=me.uv_layers.new(name='Dye')
    for loop in me.loops:a.data[loop.index].uv=uv[loop.vertex_index]
    obj=bpy.data.objects.new(name,me)
    bpy.context.collection.objects.link(obj)
    bpy.ops.object.select_all(action='DESELECT')
    obj.select_set(True)
    bpy.context.view_layer.objects.active=obj
    bpy.ops.export_scene.gltf(filepath=str(out/(name+'.glb')),export_format='GLB',use_selection=True,export_yup=True,export_materials='NONE',export_texcoords=True)
    obj.location.x=len(bpy.data.objects)*1.3
    P.clear();F.clear();uv.clear()
for j in range(3):
    n=8+j
    rim=[ray(i*tau/n+r.uniform(-.08,.08))*r.uniform(.86,1.15) for i in range(n)]
    for k,(w,h,shade) in enumerate([(19,-12,.04),(26,1,.38),(21,10,.73),(14,14,.95)]):
        row=[pt(V((p.x*w+2*k,p.y*w*.7,h*(1+j*.17)+r.uniform(-2,2))),20+j,shade) for p in rim]
        if k:join(prev,row)
        else:F.append(tuple(row[::-1]))
        prev=row
    F.append(tuple(row))
    export('BankStone'+str(j))
for j in range(2):
    for i in range(17):
        d=ray(i*2.4)
        b=d*r.uniform(0,8)
        s=Z.cross(d)
        h=r.uniform(30,62) if i<9 else r.uniform(24,42)
        width=r.uniform(1.65,3.4)
        for k,(t,w,l) in enumerate([(0,.55,.03),(.33,1,.24),(.64,.91,.52),(.86,.55,.84),(1,.018,.99)]):
            p=b+d*(t*t*h*(.38 if i<9 else .76))+Z*h*(t-.16*t**4)
            row=[pt(p+s*width*w*m+d*abs(m)*w*1.2,[0,1,2,24,25][i%5],l-.11*abs(m)) for m in (-1,0,1)]
            if k:join(prev,row,False)
            prev=row
    for i in range(j+2):
        d=ray(i*tau/(2+j))
        p=d*3
        top=Z*r.uniform(40,56)+d*r.uniform(6,12)
        stem(p,top,[(0,1,.1),(1,.67,.87)],0)
        stem(p+top,d*2+Z*13,[(0,1.25,.35),(.14,2.5,.52),(.86,2.4,.88),(1,.8,1)],10 if i else 9,9)
        stem(p+top+d*2+Z*12,Z*4,[(0,.63,.4),(1,.26,.9)],14,5)
    export('Bulrush'+str(j))
for bloom in (0,1):
    angles=[.21+i*(tau-.42)/32 for i in range(33)]
    for k,(w,h,l) in enumerate([(.04,0,.38),(.67,1.1,.68),(.97,1.45,.91),(1,.3,.58),(.05,-.18,.08)]):
        row=[pt(ray(a)*w*(20+sin(3*a)*1.6)+Z*(h+w*(1.15*sin(2*a)+.58*cos(5*a))),24 if bloom else 0,l+.05*cos(a*8)) for a in angles]
        if k:join(row,prev,False)
        prev=row
    for i in range(8):
        a=.31+i*.78
        stem(Z*.4,ray(a)*16+Z*(1+.85*sin(2*a)),[(0,.4,.52),(1,.08,.8)],1,4)
    if bloom:
        for i in range(16):
            a=i*2.4
            d=ray(a)
            s=Z.cross(d)
            for k,(t,w) in enumerate([(0,.5),(.55,3.2),(.84,2.25),(1,.05)]):
                p=Z*(2+t*(5+i*.58))+d*t*(12-i*.49)
                row=[pt(p+s*m*w+Z*abs(m)*.55,16,.26+t*.76) for m in (-1,0,1)]
                if k:join(prev,row,False)
                prev=row
        stem(Z*4,Z*9,[(0,2,.3),(.84,3.9,.91),(1,2.9,1)],17,12)
    export('Lotus' if bloom else 'Pad')
bpy.ops.wm.save_as_mainfile(filepath=str(out/'Lakeshore.blend'))
