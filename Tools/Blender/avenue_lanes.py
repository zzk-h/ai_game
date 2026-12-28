"""Footpaths in source meadow coordinates. All output poses are in Avenue world cm."""
import numpy as np
import json,random
from math import sin,cos,radians,degrees,atan2,hypot
from collections import defaultdict
from pathlib import Path

# local X of door, Y at bottom step, width, scale from avenue.py
doors={'building_home_A_red':(14,49.48,26,2.96),'building_home_B_red':(15,58.64,28,2.96),
       'building_tavern_red':(28,87.72,44,1.85),'building_church_red':(10,58.1,39,2.4),
       'building_windmill_red':(0,43,18,3.1),'building_blacksmith_red':(-25,30,19,3.1),
       'building_market_red':(0,63,37,1.95),'building_well_red':(0,38,24,1.75)}
S=2.65
def lanes(root,fields):
    data=json.loads((root/'accents.json').read_text())
    roads=data['paths']
    actors=[a for a in json.loads((root/'actors.json').read_text()) if a[1] in doors]
    assert len(actors)==len(data['aprons'])==26
    rng=random.Random(671)
    uniform=rng.uniform
    axis=np.linspace(-2560,2560,2049,dtype='f')
    road=np.full((len(axis),len(axis)),200,'f')
    def stroke(a,b,width):
        x,y=a
        dx,dy=b[0]-x,b[1]-y
        m=width+36
        i,j=np.searchsorted(axis,[min(x,b[0])-m,max(x,b[0])+m])
        l,h=np.searchsorted(axis,[min(y,b[1])-m,max(y,b[1])+m])
        X,Y=axis[None,i:j]-x,axis[l:h,None]-y
        t=np.clip((X*dx+Y*dy)/max(.00001,dx*dx+dy*dy),0,1)
        d=np.hypot(X-dx*t,Y-dy*t)-width
        road[l:h,i:j]=np.minimum(road[l:h,i:j],d)
    bands=[]
    for i,path in enumerate(roads):
        if i==5:continue # replace the tavern spur with the actual shop frontage
        for a,b in zip(path,path[1:]):stroke(a,b,(33 if i<4 else 22)+2.5*sin(a[0]/78))
    # Link the smithy to the eastern junction, avoiding the north side of H11.
    for a,b in [((430,4),(507,53)),((507,53),(610,70)),((610,70),(679,10)),((679,10),(659,-76))]:
        stroke(a,b,16)
    poses=defaultdict(list)
    stones=[]
    def slab(x,y,angle,w,d):
        # Reject stones on the sloping lakeshore or in a neighbouring walk.
        if fields['land'][round(256+y/10),round(256+x/10)]<-.2:return
        c,s=cos(angle),sin(angle)
        for X,Y,C,D,W,H in stones:
            if abs(x-X)>26 or abs(y-Y)>26:continue
            for u,v in [(c,s),(-s,c),(C,D),(-D,C)]:
                gap=abs((x-X)*u+(y-Y)*v)
                r=(w*abs(u*c+v*s)+d*abs(u*s-v*c)+W*abs(u*C+v*D)+H*abs(u*D-v*C))*.5
                if gap>r+.05:break
            else:return
        stones.append((x,y,c,s,w,d))
        kind='Flagstone'+str(rng.randrange(8))
        poses[kind].append([round(v,3) for v in (x*S,y*S,uniform(-.32,.03),degrees(angle),w*S/30,d*S/19,uniform(.84,1.12))])
    report=[]
    for actor,old in zip(actors,data['aprons']):
        label,kind,(x,y,z),yaw=actor[:4]
        angle=radians(yaw)
        right=np.array([cos(angle),sin(angle)])
        front=np.array([-right[1],right[0]])
        X,Y,W,k=doors[kind]
        A=np.array([x,y])+(X*right+Y*front)*k/S
        end=np.array(old[1])
        shop=kind=='building_tavern_red'
        if shop:end=np.array([82,171])
        if kind=='building_market_red':end=np.array([332,632])
        if kind=='building_well_red':end=np.array([-253,681])
        if kind=='building_windmill_red':end=np.array([-301,-628])
        if kind=='building_blacksmith_red':end=np.array([659,-76])
        L=np.linalg.norm(end-A)
        assert L>10
        B=A+front*min(.46*L,43)
        C=end+(B-end)*.34
        if kind=='building_market_red':B,C=A+front*35,np.array([298,766])
        if kind=='building_well_red':B,C=A+front*22,np.array([-258,749])
        if kind=='building_windmill_red':B,C=A+front*27,np.array([-334,-583])
        T=np.linspace(0,1,97)[:,None]
        curve=A*(1-T)**3+3*B*T*(1-T)**2+3*C*T*T*(1-T)+end*T**3
        dist=np.r_[0,np.cumsum(np.linalg.norm(np.diff(curve,axis=0),axis=1))]
        width=W*k/S
        def point(s):
            return np.array([np.interp(s,dist,curve[:,i]) for i in (0,1)])
        approach=curve[::4]
        stroke(A-6*front,A,width*.5+3)
        for j,(a,b) in enumerate(zip(approach,approach[1:])):
            width0=(width*.5+3)*(1-min(j/12,1))+(18 if shop else 13.6)*min(j/12,1)
            stroke(a,b,width0)
            bands.append([round(float(f),2) for f in (*a,*b,width0)])
        # A transverse pair at the landing, then broken, gently curving courses.
        length=min(dist[-1]*.87,83 if shop else 72)
        pos=1.1
        before=len(stones)
        j=0
        while pos<length:
            depth=uniform(5.6,7.5)
            t=pos+depth/2
            center=point(t)
            tangent=point(t+1)-point(t-1)
            theta=atan2(-tangent[0],tangent[1]) if j else angle
            cross=np.array([cos(theta),sin(theta)])
            row=width*uniform(.84,.99) if j<2 else uniform(17.5,22.5)
            if shop and j in (1,2,3):row=uniform(29,34)
            seam=uniform(.4,.6)
            edges=[-.5,seam-.5,.5] if row<29 else [-.5,-.15,.19,.5]
            if j>=3 and (j%3==1 or t/length>.75):
                edges=[-.5,.5]
                row=uniform(9.8,14.1)
            offset=0 if j==0 else uniform(-1.6,1.6)
            for l,r in zip(edges,edges[1:]):
                xy=center+cross*(offset+(l+r)*row*.5)
                slab(*xy,theta+uniform(-.041,.041),row*(r-l)-.85,depth)
            j+=1
            pos+=depth+(uniform(.95,1.6) if j<3 else uniform(1.85,4.5))
        report.append([label,*A.tolist(),len(stones)-before])
    # Small-scale contact tone baked only below the individual stone edges.
    occlusion=np.zeros_like(road)
    for x,y,c,s,w,d in stones:
        i,j=np.searchsorted(axis,[x-15,x+15])
        l,h=np.searchsorted(axis,[y-15,y+15])
        u,v=axis[None,i:j]-x,axis[l:h,None]-y
        fade=np.hypot(np.maximum(abs(u*c+v*s)-w*.36,0),np.maximum(abs(v*c-u*s)-d*.36,0))
        occlusion[l:h,i:j]=np.maximum(occlusion[l:h,i:j],np.exp(-(fade/2.15)**2))
    fields['road']=road
    fields['contact']=occlusion
    (root/'PavedLanes.json').write_text(json.dumps(dict(poses=poses,bands=bands,entries=report)))
    print('LANES',len(stones),'stones',len(report),'approaches',flush=True)
