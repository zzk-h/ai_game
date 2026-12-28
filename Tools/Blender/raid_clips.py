"""Copy the matching local KayKit GLB tracks onto the hands-free town rig."""
from resident_rig import ROOT, OUT, read, NAMES
import json,struct,copy
source,blob=read(next((ROOT/'Art/KayKit/Adventurers').rglob('Rogue.glb')))
def signature(g):
    return [(i,g['nodes'][i]['name'],g['nodes'][i].get('children',[])) for i in g['skins'][0]['joints']]
for role in NAMES:
    assert signature(read(OUT/f'Villager{role}.glb')[0])==signature(source),role

def extract(name,track):
    model,base=read(OUT/'VillagerFarmer.glb')
    model['nodes'][47]['name']=name
    data=bytearray(base)
    clip=copy.deepcopy(next(a for a in source['animations'] if a['name']==track))
    model['animations']=[clip]
    cache={}
    def append(i):
        if i in cache: return cache[i]
        acc=dict(source['accessors'][i])
        view=dict(source['bufferViews'][acc['bufferView']])
        offset=view.get('byteOffset',0)
        data.extend(bytes(-len(data)%4))
        view['byteOffset']=len(data)
        data.extend(blob[offset:offset+view['byteLength']])
        acc['bufferView']=len(model['bufferViews'])
        model['bufferViews'].append(view)
        cache[i]=len(model['accessors'])
        model['accessors'].append(acc)
        return cache[i]
    for s in clip['samplers']:
        s['input']=append(s['input'])
        s['output']=append(s['output'])
    data.extend(bytes(-len(data)%4))
    model['buffers']=[dict(byteLength=len(data))]
    j=json.dumps(model,separators=(',',':')).encode()
    j+=b' '*(-len(j)%4)
    dest=ROOT/'Saved/Terrain'/f'{name}.glb'
    dest.parent.mkdir(exist_ok=True,parents=True)
    dest.write_bytes(struct.pack('<4sII',b'glTF',2,28+len(j)+len(data))+struct.pack('<I4s',len(j),b'JSON')+j+struct.pack('<I4s',len(data),b'BIN\0')+data)
    print(name,track)
for name,track in [('TownPunch','Unarmed_Melee_Attack_Punch_A'),('TownCounter','Unarmed_Melee_Attack_Punch_B'),('TownHit','Hit_A'),('TownFall','Death_A')]:
    extract(name,track)
