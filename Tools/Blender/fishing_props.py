"""Generate the miniature fishing set in UE centimetres. All parts keep their authored pivots."""
import json, math, struct, zlib
from pathlib import Path
from math import sin,cos,pi,tau
import numpy as np

out=Path(__file__).resolve().parents[2]/'Saved/Terrain/Fishing'
out.mkdir(exist_ok=True)
colors='ba772f f5c776 81401d d28139 c03820 f65629 fff2ca f5b02a 12545c 218987 58b6af a7dcc9 f2e9be f0a234 ffcc66 11262d e2fbff 78e6ef'.split()
def chunk(t,d):
    return struct.pack('>I',len(d))+t+d+struct.pack('>I',zlib.crc32(t+d))
row=b'\0'+b''.join(bytes.fromhex(c)*16 for c in colors)
(out/'CatchPalette.png').write_bytes(b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',len(colors)*16,16,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(row*16))+chunk(b'IEND',b''))
verts=[];uv=[];idx=[]
V=np.array
def face(points,c):
    base=len(verts)
    for x,y,z in points:
        verts.append((x/100,z/100,y/100))
        uv.append(((c+.5)/len(colors),.5))
    for j in range(1,len(points)-1): idx.extend([base,base+j+1,base+j])
def save(name):
    b=bytearray()
    g={'asset':{'version':'2.0'},'scene':0,'scenes':[{'nodes':[0]}],'nodes':[{'name':name,'mesh':0}],
       'meshes':[{'name':name,'primitives':[{'attributes':{'POSITION':0,'TEXCOORD_0':1},'indices':2}]}],
       'accessors':[],'bufferViews':[]}
    for i,arr in enumerate([verts,uv,idx]):
        a=V(arr,dtype='<f4' if i!=2 else '<u4')
        g['bufferViews'].append(dict(buffer=0,byteOffset=len(b),byteLength=a.nbytes))
        g['accessors'].append(dict(bufferView=i,componentType=5126 if i!=2 else 5125,count=len(a),
                                   type=['VEC3','VEC2','SCALAR'][i]))
        if not i:g['accessors'][i].update(min=a.min(0).tolist(),max=a.max(0).tolist())
        b.extend(a.tobytes())
    g['buffers']=[dict(byteLength=len(b))]
    s=json.dumps(g).encode()
    s+=b' '*(-len(s)%4)
    (out/(name+'.glb')).write_bytes(struct.pack('<4sII',b'glTF',2,28+len(s)+len(b))+struct.pack('<I4s',len(s),b'JSON')+s+struct.pack('<I4s',len(b),b'BIN\0')+b)
    print(name,len(idx)//3)
    verts.clear();uv.clear();idx.clear()
def bridge(a,b,c):
    for i in range(len(a)):
        face([a[i-1],a[i],b[i],b[i-1]],c if isinstance(c,int) else c[i-1])
def ball(center,size,c,n=12,m=8):
    for j in range(m+1):
        p=pi*(.998*j/m-.499)
        ring=[V(center)+V(size)*[cos(p)*cos(a*tau/n),cos(p)*sin(a*tau/n),sin(p)] for a in range(n)]
        if j:bridge(prev,ring,c if isinstance(c,int) else c[j-1])
        prev=ring
def line(a,b,r,c,n=6):
    a,b=V(a),V(b)
    v=b-a;v=v/np.linalg.norm(v)
    u=np.cross(v,[0,0,1] if abs(v[2])<.9 else [1,0,0])
    u=u/np.linalg.norm(u);w=np.cross(v,u)
    ring=[r*(cos(i*tau/n)*u+sin(i*tau/n)*w) for i in range(n)]
    bridge([a+d for d in ring],[b+d for d in ring],c)

# Diamond mesh and segmented cork weights.
def polar(r,t,z):return V([r*cos(t),r*sin(t),z])
for j in range(7):
    ring=[polar(1+7*j,(i+.5*(j%2))*tau/16,3.9*(1-j/6)**2) for i in range(16)]
    if j:
        for i,p in enumerate(ring):
            for d in (0,1 if j%2 else -1):line(p,prev[(i+d)%16],.40,1,5)
    prev=ring
for i in range(80):
    a=i*tau/80
    line(polar(43,a,0),polar(43,a+tau/80,0),1.12,0 if i%2 else 1)
    if i%8==0:
        p=polar(43,a,0)
        direction=polar(4,a+pi/2,0)
        line(p-direction,p+direction,2.65,3,10)
        for s in (-1,1):ball(p+s*direction,[2.48,2.48,2.48],2,8,4)
ball((0,0,4),(2,2,2),0)
save('CastMesh')
ball((0,0,6),(9,9,10),[4,4,4,5,6,6,6,5,5,5,5,5],20,12)
ball((0,0,16),(2,2,4.2),7)
ball((0,0,20),(1.7,1.7,1.3),2)
save('CorkFloat')
# Nose points along X. The caudal fin swings around the shared mesh origin.
bands=[10,9,8,8,8,9,10,11,11,12,12,11]
for x,r in [(-1,.17),(1,.3),(6,.62),(12,.97),(18,1),(23,.84),(27,.52),(28,.24)]:
    ring=[V([x,5.9*r*cos(i*tau/12),8.9*r*sin(i*tau/12)]) for i in range(12)]
    if x>-1:bridge(prev,ring,bands)
    prev=ring
face(ring,12)
def fin(points,depth):
    mid=np.mean(points,axis=0)
    for i,p in enumerate(points):
        for sign in (-1,1):face([points[i-1],p,mid+sign*V(depth)],13 if i%2 else 14)
fin([(8,0,6),(10,0,12),(13,0,13),(20,0,7)],(0,1.7,0))
for sign in (-1,1):
    ball((23,sign*4.63,1.45),(2.94,1.2,3.04),6)
    ball((23.4,sign*5.25,1.6),(2.34,1,2.4),15)
    ball((24.1,sign*6.14,2.45),(.7,.34,.69),16,8,5)
    fin([(18,sign*4,-2),(11,sign*7,-6),(13,sign*8,-7),(19,sign*5,-4)],(0,.8,.6))
    for x,y,z in [(8,4.4,.24),(12,5.64,.92),(16,5.74,1.43)]:
        ball((x,y*sign,z),(.97,.52,1),14,8,5)
ball((28,0,-.47),(.7,1.8,.51),2,10,5)
save('PondFish')
fin([(2,0,1),(-8,0,8),(-11,0,8),(-8,0,0),(-11,0,-8),(-8,0,-8),(2,0,-1)],(0,2.1,0))
ball((0,0,0),(2.6,1.65,2.1),13)
save('PondTail')
for i in range(9):
    a=i*tau/9
    ball(polar(16+4*(i%2),a,5+5*sin(5*a)),(1.32,1.32,2+cos(4*a)),16 if i%2 else 17,8,5)
save('Spray')
line((0,0,0),(100,0,0),.48,1)
save('HandCord')
