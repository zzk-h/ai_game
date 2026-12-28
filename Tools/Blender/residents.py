"""Generate five textured skinned meshes. Run with Python 3, NumPy and Pillow."""
from resident_rig import NAMES, export, pivots
from math import sin,cos,pi,copysign,sqrt
import numpy as np
from PIL import Image
from io import BytesIO
import sys

working = '--working' in sys.argv

# Dyed cloth, oiled leather, enamel, hair and skin tones, in sRGB.
palette="""ffe1ab f6b075 f1975d 3a211e 23151a fff6d8 9d402c d57d46
532c21 7a422a a45b31 bd713e f2ae42 ffda76 c28636 f2bc5c
676825 838634 414821 b96939 9e4322 73331d c25b28 e1a253
345767 507887 253e48 769daf 364642 53615a 503328 856147
9c2936 bf3742 641d2c 442424 603229 813934 933820 bc4231
25243a 35334f 181827 624022 b16a2e d58a37 42445f 97632d
462835 633749 331c28 562e29 8c4d31 852c20 d89c52 f1bf70
a2a297 d6d1ba fcda91 65301d b68953 8c6544 e5965f c96d4d""".split()
atlas=np.empty((1024,1024,3),np.uint8)
rng=np.random.default_rng(81)
for i,h in enumerate(palette):
    rgb=np.array(list(bytes.fromhex(h)))
    y,x=divmod(i,8)
    v,u=np.mgrid[0:128,0:128]/128
    shade=1.12-.23*v-.09*(2*u-1)**2+.018*rng.standard_normal(v.shape)
    atlas[y*128:y*128+128,x*128:x*128+128]=np.clip(rgb*shade[:,:,None],0,255)
png=BytesIO()
Image.fromarray(atlas).save(png,format='PNG')

def power(x,e):return copysign(abs(x)**e,x)
def unit(x):return x/np.linalg.norm(x)
def mix(a,b,t):
    t=max(0,min(1,t))
    return (a,b,t)
def trunk(p):return mix(1,2,(p[1]-42)/24) if p[1]<68 else mix(2,3,(p[1]-70)/29)
def vert(p,c,j,u,v):
    a=j(p) if callable(j) else j
    i,k,t=(a,a,0) if isinstance(a,int) else a
    P.append(p)
    UV.append(((c%8+.12+.76*u)/8,(c//8+.91-.82*v)/8))
    J.append([i,k if k!=i else 0,0,0])
    W.append([1-t,t,0,0])
def surface(rings,c,j):
    prev=[]
    for h,row in enumerate(rings):
        cur=[]
        for i,p in enumerate(row):
            cur.append(len(P))
            vert(p,c,j,.5+.45*sin(2*pi*i/len(row)),h/(len(rings)-1))
        if prev:
            n=max(len(cur),len(prev))
            for i in range(n):
                a,b=prev[i%len(prev)],prev[(i+1)%len(prev)]
                d,e=cur[i%len(cur)],cur[(i+1)%len(cur)]
                if a!=b:T.append([a,d,b])
                if d!=e:T.append([d,e,b])
        prev=cur

def lat(p,rows,c,j=14,n=24,e=1,tilt=0,warp=None):
    rings=[]
    for k,(y,w,d,*args) in enumerate(rows):
        ring=[]
        x0,z0=args or (0,0)
        for i in range(n if w else 1):
            a=2*pi*i/n
            x=w*power(cos(a),e)+x0
            z=d*power(sin(a),e)+z0
            dy=warp(a,k) if warp else 0
            ring.append((p[0]+x*cos(tilt)-y*sin(tilt),p[1]+y*cos(tilt)+x*sin(tilt)+dy,p[2]+z))
        rings.append(ring)
    surface(rings,c,j)
def oval(p,r,c,j=14,e=1,tilt=0,n=14):
    rows=[]
    for i in range(11):
        a=pi*(i/10-.5)
        s=cos(a)**e if i not in [0,10] else 0
        rows.append((power(sin(a),e)*r[1],s*r[0],s*r[2]))
    lat(p,rows,c,j,n,e,tilt)
def box(p,r,c,j=14,tilt=0):
    oval(p,r,c,j,.27,tilt,12)
def stroke(pts,r,c,j=14,n=9,flat=1):
    # Parallel-transported sections along a sculpted strand.
    pts=np.array(pts,dtype=float)
    if np.isscalar(r):r=[r]*len(pts)
    rings=[[pts[0]]]
    ref=np.array([0.,0.,1.])
    for i,p in enumerate(pts):
        v=unit(pts[min(i+1,len(pts)-1)]-pts[max(i-1,0)])
        if abs(v@ref)>.97:ref=np.array([0.,1.,0.])
        right=unit(np.cross(v,ref))
        ref=np.cross(right,v)
        ring=[]
        for k in range(n):
            a=2*pi*k/n
            ring.append(p+r[i]*(right*cos(a)+ref*sin(a)*flat))
        rings.append(ring)
    rings.append([pts[-1]])
    surface(rings,c,j)
def strand(pts,r,c,j=14,flat=.65,n=10):
    path=np.array(pts)
    samples=[]
    rad=[]
    for i in range(len(pts)-1):
        a,b,d,f=path[max(i-1,0)],path[i],path[i+1],path[min(i+2,len(pts)-1)]
        for t in (0,.5):
            samples.append(b+.5*t*(d-a+t*(2*a-5*b+4*d-f+t*(3*b-a-3*d+f))))
            rad.append(r[i]*(1-t)+r[i+1]*t)
    stroke(samples+[path[-1]],rad+[r[-1]],c,j,n,flat)
def band(p,r,c,j=14,tilt=0,n=24):
    w,h,d=r
    lat(p,[(-h,0,0),(-h,w*.96,d*.96),(-h*.72,w,d),(h*.72,w,d),(h,w*.96,d*.96),(h,0,0)],c,j,n,1,tilt)
def buckle(x,y,z,j,w=6,h=5,angle=0):
    for s in [-1,1]:
        box((x-s*h*sin(angle),y+s*h*cos(angle),z),(w+1,1.1,1.1),12,j,angle)
        box((x+s*w*cos(angle),y+s*w*sin(angle),z),(1.1,h,1.1),12,j,angle)
    box((x-w*.6,y,z+1),(w*.45,.65,.8),13,j)
def medal(p,w,j):
    x,y,z=p
    oval(p,(w,w,2.2),12,j,.72,n=20)
    oval((x,y,z+1.6),(w*.76,w*.76,1),13,j,.78,n=16)
    box((x,y,z+2.5),(.6,w*.49,.45),14,j,-.28)
def badge(x,y,z,w,j):
    for k,(dx,dz,col) in enumerate([(1,0,12),(.79,1.1,40)]):
        a=w*dx
        lat((x,y,z+dz),[(-a,0,0),(-.61*a,.6*a,1.8),(-.27*a,.87*a,2),(.7*a,a,2),(.74*a,.52*a,1.9),(a,0,0)],col,j,16,.53)
    # Gold five-pointed relief.
    base=len(P)
    vert((x,y,z+6),13,j,.5,.6)
    for k in range(10):
        a=pi/2+k*pi/5
        r=w*(.63 if k%2==0 else .32)
        vert((x+r*cos(a),y+r*sin(a),z+3.3),12,j,.5,.5+.4*sin(a))
        T.append([base,base+1+k,base+1+(k+1)%10])

def body(t):
    shirt=[0,27,0,41,48][t]
    pants=[16,28,36,40,51][t]
    shoes=[9,30,59,30,8][t]
    for s in (-1,1):
        j=15 if s==1 else 19
        def leg(p):
            return mix(j+1,j,(p[1]-19)/18) if p[1]>18 else mix(j+2,j+1,(p[1]-12)/6)
        x,_,z=pivots[j+2]
        z+=1
        # Boot soles, rounded toe, counter, shaft and turned cuff.
        band((x,2.6,z+4),(15.8,2.4,20.8),8,j+2)
        oval((x,10,z+4),(15.1,9.2,19.3),shoes,j+2,.72,n=20)
        oval((x+s*1.5,10,z+13),(14.6,9.15,12.6),shoes,j+2,.85)
        band((x,16,z),(12,8,12),shoes,leg)
        band((x,22,z),(14,3.6,14),[9,43,8,43,9][t],leg)
        oval((s*18,43,z+1),(15.4,18,14.4) if t==3 else (17.5,20,17.7),pants,leg,.56,n=18)
        band((s*18.6,30,z+1),(20.3,4.3,20.4),[17,29,36,41,51][t],leg)
        if t==0:
            box((s*27,44,z+16),(7.2,8.5,3),16,j)
            box((s*27,49,z+19),(7.6,3,1.5),17,j)
            oval((s*27,48,z+20),(1,1,.8),15,j)
    oval((0,56,0),(33,16,22),pants,trunk,.68,n=22)
    oval((0,96,0),(30,25,20.6),shirt,trunk,.77,n=26)
    band((0,121,0),(13,9,13),1,3)
    if t in (0,1):
        if t==1:
            for h in (94,110):band((0,h,0),(30.3 if h<100 else 28,3.1,21.7 if h<100 else 19.8),0,3)
        band((0,75,0),(34.3,16,25.4),pants,trunk)
        box((0,91,20),(21,11.5,5.8),pants,trunk)
        if not t:
            box((0,89,26),(11,7,2),17,3)
            box((0,93,28),(11.3,1.5,1),16,3)
        for s in (-1,1):
            strand([(s*17,97,26),(s*20,110,19),(s*21,118,3),(s*20,113,-14),(s*8,89,-25)],[5,5,5,5,4],9 if not t else 30,3,.53)
            if t: buckle(s*17,98,29,3,5,4)
            else: medal((s*17,98,28),4,3)
    if t==2:
        lat((0,0,0),[(32,0,0),(33,43,31),(37,43,31),(60,35,26),(67,31,24),(68,0,0)],36,trunk,32,warp=lambda a,k:1.1*cos(8*a))
        for k in range(12):
            a=2*pi*k/12
            stroke([(43*cos(a),35,31*sin(a)),(33*cos(a),63,24*sin(a))],[1.3,.6],35,trunk)
        oval((0,85,0),(34,28,26),32,trunk,.68,n=24)
        band((0,66,0),(35,1.7,26),12,trunk)
        for s in (-1,1):
            stroke([(s*22,113,13),(s*17,105,23),(0,93,26)],1.35,12,3)
            oval((s*5,109,25),(5,9,3.5),0,3,.55,s*.5)
        oval((0,113,27),(4,4,3.5),58,3)
        for h in (87,77):medal((0,h,26),2.6,trunk)
    if t==3:
        # Keep the gold piping clear of the moving thighs on the forward stride.
        lat((0,0,0),[(47,0,0),(47,40,31),(52,40,31),(73,32,24),(86,34,25),(109,33,23),(117,20,16),(118,0,0)],40,trunk,32,.79)
        lat((0,0,0),[(48,0,0),(48,40.6,31.6),(50,40.6,31.6),(50,0,0)],12,trunk,32,.79)
        band((0,118,0),(18,5,17),40,3)
        band((0,122,0),(18.5,1.2,17.5),12,3)
        badge(14,101,22,7,3)
        for h in (81,93,105):medal((-3,h,25),3.2,trunk)
    if t==4:
        oval((0,83,0),(34,32,25),34,trunk,.8,n=22)
        lat((0,0,-21),[(39,0,0),(43,42,13),(61,39,12),(110,33,10),(114,0,0)],51,trunk,32,warp=lambda a,k:5*cos(16*a) if k==1 else 0)
        lat((0,0,0),[(98,0,0),(100,44,30),(112,34,25),(123,25,20),(122,0,0)],51,3,32,warp=lambda a,k:2*cos(16*a) if k==1 else 0)
        for i in (-1,0,1):box((i*10+6,54,24),(7,11+3*(i==0),2),32,trunk,.22)
    if t in (0,3,4):
        band((0,68,0),(35.8,5.5,26.7),9 if t!=3 else 8,trunk)
        if t!=4:
            buckle(0,68,28,trunk)
            box((-23,66,22),(7,9,4),8,trunk)
            box((-23,70,26),(7.1,4,1.5),10,trunk)
            oval((-23,69,28),(1.5,1.5,1),12,trunk)
    if t in (1,2,4):
        strand([(25,113,8),(20,102,23),(4,86,29),(-19,68,27),(-26,59,24)],[4.5]*5,[0,15,11,0,9][t],trunk,.54)
        strand([(25,113,8),(24,115,-10),(14,98,-25),(-17,68,-25),(-31,61,-14),(-34,60,3),(-28,61,25)],[4.5]*7,[0,15,11,0,9][t],trunk,.6)
        if t==4:buckle(6,89,31,3,6,5,.73)
def arms(t):
    for s in (-1,1):
        j=4 if s==1 else 9
        shoulder,elbow,wrist,hand=pivots[j:j+4].copy()
        shoulder[1]-=3
        palm=hand+np.array([s*1,-5,3])
        def arm(p):
            return mix(j+1,j,(p[1]-89)/15) if p[1]>=88 else mix(j+2,j+1,(p[1]-76)/11)
        def grip(p):return mix(j+3,j+2,(p[1]-71)/9)
        shirt=[0,27,0,40,48][t]
        glove=[9,1,1,1,9][t]
        cuff=[0,0,58,41,49][t]
        upper=elbow*.70+shoulder*.30
        mid=elbow*.59+wrist*.41
        stroke([elbow,mid,wrist,palm],[10.4,10.5,9.1,8.8],shirt if t>2 else 1,arm,14)
        stroke([shoulder,upper,elbow,mid],[14,15,17 if t==2 else 14,13],shirt,arm,16)
        if t==1:
            stroke([.42*shoulder+.58*upper,.10*shoulder+.90*upper],15.6,0,arm,16)
        if t==3:
            box((s*28,116,0),(9,2.5,9),41,j,-s*.23)
            box((s*30,118,0),(4,1.1,7),12,j,-s*.23)
        v=unit(wrist-elbow)
        h=mid if t<3 else wrist-3*v
        b=14.7 if t<3 else 12.9
        stroke([h-5*v,h-4*v,h+3*v,h+4*v],[b-1,b,b,b-1],cuff,arm,16)
        if t==3: stroke([h-5*v,h-2*v],13.3,12,arm,16)
        if t in (0,4):stroke([wrist-3*v,wrist-2*v,wrist+4*v,wrist+5*v],[10,11.6,11.6,10],glove,grip,16)
        g=j+3
        oval(palm,(11.2,12.4,11.5),glove,grip,.86,s*.41,18)
        oval(palm+[-s*7,.4,6.5],(5.4,7.7,5.9),glove,g,.94,-s*.45)
        if t==0 and s==-1 and not working:
            for i in (-1,0,1):
                root=palm+[0,-5,6]
                tip=root+[i*5-10,-20,10]
                stroke([palm+[3,4,4],tip],1.7,14,g)
                for k in range(3):
                    for sign in (-1,1):
                        a=tip+[-2*k,-5*k,2*k]
                        stroke([a,a+[sign*3-1,-4,1],a+[sign*5-4,-10,3]],[1.5,3,.25],12 if (i+k)%2 else 13,g)
                stroke([tip+[-4,-9,4],tip+[-6,-14,6],tip+[-7,-21,7]],[2,3,.25],12,g)
            for k in (0,2.5):band(palm+[-5,-14-k,11],(7,1.3,5),15,g,-.34,14)
        if t==2 and s==1 and not working:
            # Ledger in the crook of the hand. Both covers and page block follow the palm.
            x,y,z=palm+[-9,13,9]
            for dz,c in [(-4,34),(4,34),(0,58)]:
                box((x,y,z+dz),(11 if dz else 10,15 if dz else 14,1.3 if dz else 3.4),c,g,.21)
            box((x-11,y-2,z),(1.6,15,5),35,g,.21)
            for k in (-1,1):box((x+9*k-3,y+13+2*k,z+5),(2.2,2.2,.8),12,g,.21)
            oval(palm+[-4,1,14],(5,6.5,3.6),1,g,1,-.4)
    if t==1:
        p=(-27,57,31)
        oval(p,(18,14,13),14,2,.62)
        for h in (-7,0,7):band((-27,57+h,31),(18.6,1.3,13.6),15,2)
        for i in range(9):
            a=i*pi/8
            stroke([(-27+15*cos(a),47,31+11*sin(a)),(-27+18*cos(a),57,31+13*sin(a)),(-27+17*cos(a),67,31+12*sin(a))],[1.1,1.7,1.1],23,2)
        band((-27,68,31),(19,2.3,14),15,2)
        band((-27,70,31),(16,1,11),43,2)
        oval((-24,72,33),(4,8,3),56,2)
        for s in (-1,1):oval((-24+4*s,79,33),(3,7,2.6),57,2,.8,-s*.64)
    if t==2:
        box((-28,61,30),(19,14,8),19,2,-.15)
        box((-27,66,38),(18,8,2),11,2,-.15)
        medal((-28,61,41),5.4,2)
    if t==4:
        oval((24,73,-40),(23,26,20),54,2,.9,-.3,n=22)
        strand([(22,84,-40),(27,107,-27),(33,114,-8),(28,114,14),(22,108,26)],[14,9,7,6,3],55,3)
        for i in [-1,1]:band((27,100+i*2,-36),(12,2,11),15,3)
        oval((27,106,-38),(12,6,11),54,3)

def face(t):
    hair=[20,8,35,44,35][t]
    light=[22,9,36,45,36][t]
    skin=1
    oval((0,162,1),(40,38,37),skin,14,.825,n=44)
    def front(x,y):
        return 1+37*max(.001,1-abs(x/40)**(2/.825)-abs((y-162)/38)**(2/.825))**(.825/2)
    # Sculpted nape and a series of overlapping tapered locks.
    if t==2:
        oval((0,172,-10),(45,43,38),hair,14,.92,n=30)
    else:
        oval((0,159,-9),(43,34,36),hair,14,.92,n=30)
    for i in range(9):
        a=pi*i/8
        x,z=38*cos(a),-33*sin(a)
        oval((x,151 if t!=2 else 147,z-5),(10,17 if t!=2 else 24,12),light if i%3==0 else hair,14,.96,-cos(a)*.22)
    for s in (-1,1):
        oval((s*39,150,6),(8,9,7),skin)
        oval((s*42,150,10),(4,5,2.6),2)
        if t!=4:
            strand([(s*31,188,14),(s*38,172,17),(s*38,160,18),(s*36,150,17)],[6,7,5,.7],hair)
        x=s*(14 if t!=1 else 13)
        y=156 if t!=4 else 158
        z=front(x,y)
        oval((x,y,z),(3.75,6.2,2.2),4,14,.86,n=16)
        oval((x-1,y+2.6,z+1.95),(.69,.9,.48),0,14,n=9)
        if t in (0,2):
            strand([(x+s,160,z),(x+s*4,160,z+.1),(x+s*6,162,z-.3)],[1.25,1,.18],4)
        angle=[.11,.07,.16,.30,.36][t]*s
        by=167.5 if t in [3,4] else 168
        oval((x+s,by,front(x+s,by)+.65),(6 if t==0 else 7.3,2 if t in [0,2] else 2.65,1.9),8 if t==3 else hair,14,.48,angle)
        if t==0:
            for k in (0,1,2):
                a=s*(21+k*2)
                b=149+k%2*1.6
                oval((a,b,front(a,b)),(.6,.6,.55),62,n=8)
    if t!=4:
        oval((0,150,38),(3.5 if t!=1 else 6.8,3.6 if t!=1 else 6.2,3.7 if t!=1 else 6.5),2,n=18)
        if t!=1:
            stroke([(x,140+.036*x*x,front(x,140+.036*x*x)+.24) for x in range(-8,9,2)],.67,6)
    if t in (0,2,4):
        strand([(10,195,22),(5,187,31),(-2,179,35),(-13,175,35),(-27,172,30)],[5,10,10,7,.35],light,flat=.67,n=14)
        for s in (-1,1):
            if t==4:
                strand([(s*8,188,23),(s*19,181,26),(s*29,173,24),(s*32,158,22)],[5,7,6,.6],hair,n=14)
            else:
                strand([(s*9,193,24),(s*23,185,29),(s*32,174,26),(s*40,158,18)],[7,10,8,.6],hair,n=14)
    if t==0:
        for s in (-1,1):
            for k in range(3):
                oval((s*(34+3*k),137-6*k,-7+3*k),(10,11,10),20 if k==1 else 22,14,.88,s*.41)
            band((s*42,119,0),(9.5,3,10),18,14,s*.4)
            strand([(s*42,118,0),(s*46,111,3),(s*49,105,4),(s*50,100,4)],[5,9,6,.25],20,flat=.98,n=14)
        p=(0,0,0)
        def brim(a,k):return 9*sin(a)+2*cos(2*a)+5*cos(a)
        lat(p,[(169,0,0),(168,65,62),(170,69,65),(174,69,65),(176,66,62),(184,48,45),(193,45,43),(201,40,38),(210,31,30),(216,18,17),(217,0,0)],15,14,48,warp=brim)
        lat(p,[(184,0,0),(184,49,46),(186,49,46),(196,44,43),(197,0,0)],16,14,40,warp=brim)
        for k,(y,w,d) in enumerate([(175,67,63),(179,59,55),(203,39,37),(211,30,29)]):
            stroke([(w*cos(a),y+brim(a,0),d*sin(a)) for a in np.linspace(0,2*pi,45)],.65,23,14,6)
        for a in np.linspace(0,2*pi,25)[:-1]:
            stroke([(w*cos(a),y+brim(a,0),d*sin(a)) for w,y,d in [(69,170,65),(68,175,64),(50,184,47)]],.55,23,14,6)
        for s in (-1,1):oval((-41+s*6,191,31),(12,6,6),16,14,.7,-s*.5)
        for i in range(8):
            a=i*pi/4
            oval((-37+7*cos(a),194+7*sin(a),36+3*cos(a)),(5,2.7,3),5,14,.87,a,10)
        oval((-37,194,39),(4.5,4.3,4),12)
    if t==1:
        for k in range(11):
            a=k*pi/10
            oval((35*cos(a),145-12*sin(a),5+26*sin(a)),(7.5,10+2*cos(a*4),7.7),9 if k%3 else 8,14,.56,-cos(a)*.3)
        for s in (-1,1):
            strand([(0,146,38),(s*9,145,38),(s*17,142,35),(s*22,138,32)],[3.2,4.5,3.4,.3],8)
        def wave(a,k):return 5*sin(a)+3*cos(a)-3*cos(a*3)
        lat((0,0,0),[(169,0,0),(169,57,55),(172,59,56),(187,45,44),(207,42,40),(213,36,35),(214,0,0)],25,14,40,warp=wave)
        lat((0,0,0),[(185,0,0),(186,47,46),(195,45,44),(196,0,0)],26,14,40,warp=wave)
        stroke([(-25,214,23),(-31,198,36),(-32,177,45)],1.1,12)
        oval((-32,190,41),(8,9,7),39)
        band((-32,190,41),(8.4,3,7.4),0)
    if t==2:
        for s in (-1,1):
            strand([(s*29,184,10),(s*40,165,14),(s*42,143,15),(s*33,136,22),(s*28,144,27)],[8,12,12,8,.45],36,flat=.92,n=14)
            stroke([(s*15+10.3*cos(a),156+10.3*sin(a),42-s*2*cos(a)) for a in np.linspace(0,2*pi,33)],1.12,12,14,8)
            stroke([(s*25,157,40),(s*35,157,29),(s*42,158,9)],1,12)
        strand([(-5,157,42),(0,159,42),(5,157,42)],[1,1.25,1],12)
        lat((-2,192,-2),[(-12,0,0),(-11,45,42),(-6,50,47),(2,51,47),(12,46,42),(20,35,32),(25,16,14),(26,0,0)],32,14,42,1,.29)
        medal((-31,191,40),8,14)
    if t==3:
        for s in (-1,1):
            strand([(s*30,179,15),(s*40,169,13),(s*47,165,11),(s*53,166,10)],[10,8,5,.3],44)
        lat((0,0,0),[(171,0,0),(173,46,43),(188,47,44),(193,54,50),(201,55,51),(211,44,41),(219,15,15),(220,0,0)],40,14,40)
        band((0,181,0),(47.7,5,45),42,14,n=40)
        oval((0,174,34),(41,3.4,23),42,14,.78,n=32)
        for s in (-1,1):medal((s*39,181,26),4,14)
        badge(0,198,51,12,14)
    if t==4:
        # Open hood: full dome behind the head and a continuous padded lip.
        lat((0,0,-14),[(118,0,0),(123,38,32),(142,53,45),(170,54,44),(193,44,45),(210,29,39,-7,1),(218,13,15,-16,-5),(220,0,0,-19,-7)],48,14,32)
        strand([(-7,208,-22),(-24,215,-31),(-45,209,-40)],[12,11,.35],48,flat=1,n=16)
        for s in (-1,1):
            strand([(0,198,34),(s*21,188,34),(s*43,165,28),(s*49,147,19),(s*40,130,17),(s*13,117,21)],[11,12,12,12,12,8],49,flat=1.58,n=16)
        oval((0,197,34),(10,11.2,17.5),49,14,n=20)
        for k in range(2):box((-32+k*7,176+7*k,51),(4,1.6,2.4),15,14,-.73)
        lat((0,0,0),[(106,0,0,0,36),(119,16,12,0,26),(134,34,28,0,12),(147,44,37,0,5),(150,43,37,0,5),(150,0,0)],38,14,32,.76)

for t,role in enumerate(NAMES):
    if working and t not in (0,2): continue
    P,T,J,W,UV=[],[],[],[],[]
    body(t)
    arms(t)
    face(t)
    export(('Hands' if working else 'Villager')+role,P,T,UV,J,W,png.getvalue())
