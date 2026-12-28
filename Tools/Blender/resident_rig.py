"""Reuse the project's KayKit joint hierarchy and clips. Sculpt in centimetres, +Z forward."""
from pathlib import Path
import numpy as np
import json, struct, copy

ROOT=Path(__file__).resolve().parents[2]
OUT=ROOT/'Design/TownPlan/Characters/Models'
OUT.mkdir(exist_ok=True)
NAMES=['Farmer','Fisher','Merchant','Officer','Bandit']

def read(path):
    data=path.read_bytes()
    size=struct.unpack_from('<I', data,12)[0]
    return json.loads(data[20:20+size]),data[28+size:]

def values(idx):
    a=src['accessors'][idx]
    v=src['bufferViews'][a['bufferView']]
    return np.frombuffer(blob,'<f4',v['byteLength']//4,v.get('byteOffset',0)).reshape(a['count'],-1)

def pose(frame=0):
    anim=src['animations'][0]
    nodes=copy.deepcopy(src['nodes'])
    for ch in anim['channels']:
        target=ch['target']
        a=values(anim['samplers'][ch['sampler']]['output'])
        nodes[target['node']][target['path']]=a[min(len(a)-1,frame)]
    mats={}
    def visit(i,p):
        n=nodes[i]
        x,y,z,w=n.get('rotation',[0,0,0,1])
        r=np.array([[1-2*y*y-2*z*z,2*x*y-2*z*w,2*x*z+2*y*w],
            [2*x*y+2*z*w,1-2*x*x-2*z*z,2*y*z-2*x*w],
            [2*x*z-2*y*w,2*y*z+2*x*w,1-2*x*x-2*y*y]])
        m=np.eye(4)
        m[:3,:3]=r*np.array(n.get('scale',[1,1,1]))
        m[:3,3]=n.get('translation',[0,0,0])
        mats[i]=p@m
        for j in n.get('children',[]): visit(j,mats[i])
    visit(53,np.eye(4))
    sk=src['skins'][0]
    bind=values(sk['inverseBindMatrices']).reshape(-1,4,4).transpose(0,2,1)
    world=np.array([mats[j] for j in sk['joints']])
    return world@bind,world[:,:3,3]*100

src,blob=read(ROOT/'Saved/S2/TownFarmer.glb' if (ROOT/'Saved/S2/TownFarmer.glb').exists() else OUT/'VillagerFarmer.glb')
idle,pivots=pose()
if __name__=='__main__':
    for i,j in enumerate(src['skins'][0]['joints'][:23]):
        print(i,src['nodes'][j]['name'],pivots[i].round(2))
    print(str(src['nodes'][47])[:200])

def export(name,points,tri,uv,bones,weights,png):
    g=copy.deepcopy(src)
    d=bytearray()
    g['nodes'][47]['name']=name
    for node in g['nodes']: node.pop('extras',None)
    g['accessors'],g['bufferViews']=[],[]
    def view(b):
        d.extend(b'\0'*(-len(d)%4))
        g['bufferViews'].append(dict(buffer=0,byteOffset=len(d),byteLength=len(b)))
        d.extend(b)
        return len(g['bufferViews'])-1
    def acc(data,typ,ct=5126):
        a=np.array(data,dtype={5126:'<f4',5123:'<u2',5125:'<u4'}[ct])
        assert np.isfinite(a).all()
        item=dict(bufferView=view(a.tobytes()),componentType=ct,count=len(a),type=typ)
        if ct==5126:
            item.update(min=a.min(axis=0).tolist(),max=a.max(axis=0).tolist())
        g['accessors'].append(item)
        return len(g['accessors'])-1
    used={}
    def keep(i):
        if i not in used: used[i]=acc(values(i),src['accessors'][i]['type'])
        return used[i]
    for s in g['skins']: s['inverseBindMatrices']=keep(s['inverseBindMatrices'])
    for a in g['animations']:
        for s in a['samplers']:
            for key in ('input','output'): s[key]=keep(s[key])
    p=np.array(points)*.01
    w=np.array(weights)
    assert np.allclose(w.sum(axis=1),1) and w.min()>=0
    skin=np.sum(idle[np.array(bones)]*w[:,:,None,None],axis=1)
    p=(np.linalg.inv(skin)@np.column_stack((p,np.ones(len(p))))[:,:,None])[:,:3,0]
    t=np.array(tri)
    a,b,c=p[t].transpose(1,0,2)
    n=np.cross(b-a,c-a)
    lengths=np.linalg.norm(n,axis=1)
    assert lengths.min()>1e-12
    norm=np.zeros_like(p)
    for k in range(3): np.add.at(norm,t[:,k],n/lengths[:,None])
    norm/=np.linalg.norm(norm,axis=1)[:,None]
    attr=dict(POSITION=acc(p,'VEC3'),NORMAL=acc(norm,'VEC3'),TEXCOORD_0=acc(uv,'VEC2'),
              JOINTS_0=acc(bones,'VEC4',5123),WEIGHTS_0=acc(w,'VEC4'))
    g['meshes']=[dict(name=name,primitives=[dict(attributes=attr,indices=acc(t.flatten(),'SCALAR',5125),material=0)])]
    g['images']=[dict(name=name+'Dye',mimeType='image/png',bufferView=view(png))]
    g['textures']=[dict(source=0)]
    g.pop('samplers',None)
    g['materials']=[dict(name=name+'Cloth',pbrMetallicRoughness=dict(baseColorTexture=dict(index=0),metallicFactor=0,roughnessFactor=.78))]
    d.extend(b'\0'*(-len(d)%4))
    g['buffers']=[dict(byteLength=len(d))]
    j=json.dumps(g,separators=(',',':')).encode()
    j+=b' '*(-len(j)%4)
    (OUT/(name+'.glb')).write_bytes(struct.pack('<4sII',b'glTF',2,28+len(j)+len(d))+struct.pack('<I4s',len(j),b'JSON')+j+struct.pack('<I4s',len(d),b'BIN\0')+d)
    print(name,len(p),'vertices',len(tri),'triangles')
