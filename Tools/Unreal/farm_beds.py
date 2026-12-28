"""Run once after breeze.py. Reassign planting transforms without moving any plant or road."""
from collections import Counter, defaultdict, deque
import unreal as ue

def split_beds(points):
    # Anchor one bed per original tag. Two small islands have no old hex centre.
    anchors={'-3,-1':(-636,-182),'4,-3':(533,-457)}
    buckets=defaultdict(list)
    cell=85
    for i,(x,y,key) in enumerate(points):
        buckets[x//cell,y//cell].append(i)
    result={}
    queue=deque()
    for k in sorted({key for _,_,key in points}):
        q,r=map(int,k.split(','))
        x,y=anchors.get(k,(q*200+r*100,r*173.20508))
        seed=min((i for i,p in enumerate(points) if p[2]==k),
                 key=lambda i:(points[i][0]-2.65*x)**2+(points[i][1]-2.65*y)**2)
        result[seed]=k
        queue.append(seed)
    while queue:
        i=queue.popleft()
        x,y,_=points[i]
        for a in (-1,0,1):
            for b in (-1,0,1):
                for j in buckets.get((x//cell+a,y//cell+b),()):
                    if j in result: continue
                    u,v,_=points[j]
                    if (u-x)**2+(v-y)**2<cell**2:
                        result[j]=result[i]
                        queue.append(j)
    return result

source='/Game/AITown/Maps/Breeze_Paved_Avenue_L_ToyTown_Meadow_v4'
target=source.replace('/Maps/', '/Maps/Crops_')
editor=ue.EditorLoadingAndSavingUtils
actors=ue.get_editor_subsystem(ue.EditorActorSubsystem)

def read(path):
    world=editor.load_map(path)
    assert world.get_path_name().split('.')[0]==path
    plots={}
    for actor in actors.get_all_level_actors():
        if not isinstance(actor,ue.TownScenery): continue
        tags=list(map(str,actor.get_editor_property('tags')))
        if 'FarmPlanting' not in tags: continue
        key,=[s[5:] for s in tags if s.startswith('Plot=')]
        assert key not in plots
        plots[key]=actor.get_editor_property('pieces')
    assert len(plots)==22
    rows=[(key,plots[key].get_instance_transform(i,True))
          for key in sorted(plots) for i in range(plots[key].get_instance_count())]
    return world,plots,rows

def signature(rows):
    return Counter((round(t.translation.x,2),round(t.translation.y,2)) for _,t in rows)

if not ue.EditorAssetLibrary.does_asset_exist(target):
    original=editor.load_map(source)
    assert original.get_path_name().split('.')[0]==source and editor.save_map(original,target)
world,plots,rows=read(target)
positions=signature(rows)
ids=split_beds([(t.translation.x,t.translation.y,key) for key,t in rows])
assert len(ids)==len(rows)==1501 and set(ids.values())==set(plots)
if any(ids[i]!=k for i,(k,t) in enumerate(rows)):
    for key,c in plots.items():
        stamps=[t for i,(_,t) in enumerate(rows) if ids[i]==key]
        c.clear_instances()
        c.add_instances(stamps,False,True,False)
        assert c.get_instance_count()==len(stamps)
    assert world.get_path_name().split('.')[0]==target and editor.save_map(world,target)
    world,plots,updated=read(target)
    assert signature(updated)==positions
    assert Counter(k for k,t in updated)==Counter(ids.values())
ue.log('FARM verified beds '+str(Counter(ids.values())))
