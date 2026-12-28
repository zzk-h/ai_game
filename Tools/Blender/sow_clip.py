"""Build the resident sow loop, or pass --cast for the ten-second fishing sequence."""
from resident_rig import ROOT, OUT, read, NAMES
import sys
from math import sin, cos, radians, pi
import numpy as np
import json, struct

g, buf = read(OUT/'VillagerFarmer.glb')
casting='--cast' in sys.argv
duration=10 if casting else 2
name='TownCastNet' if casting else 'TownSow'
def joint_signature(model):
    return [(i,model['nodes'][i]['name'],model['nodes'][i].get('children',[]))
            for i in model['skins'][0]['joints']]
for look in NAMES:
    assert joint_signature(read(OUT/('Villager'+look+'.glb'))[0])==joint_signature(g),look
data = bytearray(buf)
anim = g['animations'][0]
anim['name'] = name[4:]
g['nodes'][47]['name'] = name
parents = {child:i for i,n in enumerate(g['nodes']) for child in n.get('children',[])}
def mul(a,b):
    return np.r_[a[3]*b[:3]+b[3]*a[:3]+np.cross(a[:3],b[:3]),a[3]*b[3]-np.dot(a[:3],b[:3])]
def inv(a): return a*np.array([-1,-1,-1,1])
def turn(axis,degrees):
    t=radians(degrees)*.5
    return np.r_[np.eye(3)[axis]*sin(t),cos(t)]
def unit(v): return v/np.linalg.norm(v)
def aim(a,b):
    a,b=unit(a),unit(b)
    return unit(np.r_[np.cross(a,b),1+np.dot(a,b)])
def rotate(q,v): return mul(mul(q,np.r_[v,0]),inv(q))[:3]
def rest(i):
    a=g['accessors'][i]
    b=g['bufferViews'][a['bufferView']]
    return np.frombuffer(buf,dtype='<f4',count=4 if a['type']=='VEC4' else 3,
                         offset=b.get('byteOffset',0)+a.get('byteOffset',0)).astype(float)
def put(arr,typ):
    data.extend(b'\0'*(-len(data)%4))
    raw=np.array(arr,dtype='<f4').tobytes()
    g['bufferViews'].append(dict(buffer=0,byteOffset=len(data),byteLength=len(raw)))
    data.extend(raw)
    a=dict(bufferView=len(g['bufferViews'])-1,componentType=5126,count=len(arr),type=typ)
    if typ=='SCALAR': a.update(min=[0],max=[duration])
    g['accessors'].append(a)
    return len(g['accessors'])-1

times=np.linspace(0,duration,duration*30+1)
time=put(times,'SCALAR')
keys=[(c['target']['node'],c['target']['path']) for c in anim['channels']]
base={k:rest(anim['samplers'][c['sampler']]['output']) for k,c in zip(keys,anim['channels'])}
identity=turn(0,0)
def world(i):
    if i not in parents: return identity
    return mul(world(parents[i]),base.get((i,'rotation'),identity))
rot={i:world(i) for i,path in keys if path=='rotation'}
tracks={k:[] for k in keys}
def ease(t,start,end):
    u=max(0,min(1,(t-start)/(end-start)))
    return u*u*(3-2*u)
for t in times:
    bend=(1-cos(pi*t))*.5
    toss=sin(2*pi*(t-.05))*bend
    # Absolute offsets in model space: fold the knees while keeping both feet planted.
    dq={27:identity,18:turn(0,37*bend),17:mul(turn(1,10*toss),turn(0,52*bend)),15:turn(0,26*bend)}
    if casting:
        # Gather, swing back, release at 3.2s, then tighten the line twice.
        hold=ease(t,0,.8)-ease(t,9,10)
        back=ease(t,1,2.6)-ease(t,2.6,3.25)
        reach=ease(t,2.65,3.28)-ease(t,3.65,5.25)
        pull=sum(ease(t,a,a+.6)-ease(t,a+.6,a+1.38) for a in (5.3,7.3))
        bend=.24*hold+.56*back+.32*reach-.14*pull
        yaw=39*back-30*reach+8*pull
        lean=9*hold-7*back+18*reach-11*pull
        dq[18]=mul(turn(1,yaw*.5),turn(0,lean*.6))
        dq[17]=mul(turn(1,yaw),turn(0,lean))
        dq[15]=mul(turn(1,yaw*.25),turn(0,lean*.4+6*hold))
    shifts=[]
    for up,lo,foot in [(22,21,20),(26,25,24)]:
        dq[up]=turn(0,-33*bend)
        dq[lo]=turn(0,52*bend)
        dq[foot]=identity
        delta=np.zeros(3)
        for i,j in [(up,lo),(lo,foot)]:
            vec=rotate(rot[i],base[j,'translation'])
            delta+=vec-rotate(dq[i],vec)
        shifts.append(delta)
    for side,up,lo,wrist in [(1,5,4,3),(-1,14,13,12)]:
        for i,j,goal in [(up,lo,[side*.17,-1,.31]),(lo,wrist,[-side*.45+.53*toss,-.95,.46+.35*toss])]:
            v=rotate(rot[i],base[j,'translation'])
            weight=bend
            if casting:
                weight=hold
                goal=[side*.36+.58*back-.36*reach,-.9+.66*reach,.43+.88*reach-.65*pull] if i==up else [
                    -side*.37+.45*back-.23*reach,.13+.13*reach+.33*pull,1]
            dq[i]=unit((1-weight)*identity+weight*aim(v,goal))
    for k in keys:
        i,path=k
        value=base[k]
        if path=='rotation' and i in dq:
            parent=parents[i]
            value=mul(inv(mul(dq.get(parent,identity),rot[parent])),mul(dq[i],rot[i]))
        if i==27 and path=='translation':
            value=value+rotate(inv(rot[46]),np.mean(shifts,axis=0))
        tracks[k].append(value)
anim['samplers']=[]
for c,k in zip(anim['channels'],keys):
    c['sampler']=len(anim['samplers'])
    anim['samplers'].append(dict(input=time,output=put(tracks[k],'VEC4' if k[1]=='rotation' else 'VEC3'),interpolation='LINEAR'))
g['buffers']=[dict(byteLength=len(data))]
j=json.dumps(g,separators=(',',':')).encode()
j+=b' '*(-len(j)%4)
path=ROOT/'Saved/Terrain'/(name+'.glb')
print(name, duration, 'seconds, verified rigs:', NAMES)
path.write_bytes(struct.pack('<4sII',b'glTF',2,28+len(j)+len(data))+struct.pack('<I4s',len(j),b'JSON')+j+struct.pack('<I4s',len(data),b'BIN\0')+data)
