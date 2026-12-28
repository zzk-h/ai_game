"""Make a full-size street preview without altering Timber or the player."""
import unreal as u
from collections import Counter
from pathlib import Path
import math,json

base='/Game/AITown/Maps/Timber_L_ToyTown_Meadow_v4'
target='/Game/AITown/Maps/Avenue_L_ToyTown_Meadow_v4'
eas=u.get_editor_subsystem(u.EditorActorSubsystem)
editor=u.EditorLoadingAndSavingUtils
lib=u.EditorAssetLibrary
S=2.65  # also used by UTownWalkMap::OnWorldBeginPlay
home,store,station,mill,forge=2.96,1.85,2.4,3.1,3.1
buildings={'building_home_A_red':home,'building_home_B_red':home,
           'building_tavern_red':store,'building_church_red':station,
           'building_windmill_red':mill,'building_blacksmith_red':forge,
           'building_market_red':1.95,'building_well_red':1.75}
skins={'Cottage':home,'CottageGarden':home,'BalconyHouse':home,'BalconyFlowers':home,
       'Grocer':store,'GrocerGoods':store,'WatchHouse':station,'WatchInsignia':station}
def load(path):
    w=editor.load_map(path)
    assert w.get_path_name().split('.')[0]==path
    return w
def scale(p,f,z=None):
    return u.Vector(p.x*f,p.y*f,p.z*(f if z is None else z))
def resize(t,f,s):
    t.translation=scale(t.translation,f,1)
    t.scale3d=scale(t.scale3d,s)
    return t
def count():
    return {a.get_actor_label():a.get_editor_property('pieces').get_instance_count() for a in eas.get_all_level_actors() if isinstance(a,u.TownScenery)}
def pose(a,p,s):
    a.set_actor_scale3d(s)
    a.set_actor_location(p,False,True)
def move_group(c,kind,label):
    # These are small instance groups with individual pivot points.
    for i in range(c.get_instance_count()):
        t=c.get_instance_transform(i,True)
        p=u.Vector(*t.translation.to_tuple())
        if kind in skins:
            t=resize(t,S,skins[kind])
        elif label.startswith('Goods_') or kind=='Produce':
            # Keep small props at hand height, but outside the moved facade.
            locs={'PineCrate':[(165,199),(214,162)],'AppleTray':[(165,199)],'LinenTray':[(214,162)],
                  'OakCask':[(159,128),(204,116)],'MarketPennant':[(204,206)],'Produce':[(-61,179)]}
            x,y=locs[kind][i]
            k=1.42 if kind!='Produce' else 1.48
            t.translation=u.Vector(x,y,.35+(p.z-.35)*k)
            t.scale3d=scale(t.scale3d,k)
        elif kind in ('Sheaf','Anvil'):
            t=resize(t,S,1.6)
            if kind=='Anvil':t.translation=u.Vector(2010,-226,p.z)
        elif kind.startswith('Fir'):
            t=resize(t,S,2.28)
            # Yard trees share a pivot with their original navigation obstacles.
            k=(round(p.x),round(p.y))
            if k in yards:
                ox,oy=yards[k]
                t.translation=u.Vector(p.x*S+ox,p.y*S+oy,p.z)
        else:
            raise ValueError((kind,label))
        assert c.update_instance_transform(i,t,True,i+1==c.get_instance_count(),True)
def transform_static(a):
    p=a.get_actor_location()
    s=a.get_actor_scale3d()
    name=a.get_actor_label()
    kind=a.static_mesh_component.static_mesh.get_name()
    q=scale(p,S,1)
    k=S
    if kind=='Plane':return
    if kind in ('MeadowLand','MeadowLake','Cube'):
        # Leave relief, water and floor heights in their original Z reference.
        pose(a,q,scale(s,S,1))
        return
    if kind in buildings:
        k=buildings[kind]
        if kind=='building_church_red':
            # The hidden church bounds are narrower than the watchtower wall.
            pose(a,q,u.Vector(s.x*3.05,s.y*2.5,s.z*station))
            return
    elif name.startswith('Shop_'):
        goods={'Shop_CrateStack_Base':(165,199),'Shop_CrateStack_Top':(165,199),
               'Shop_CrateSide_Base':(214,162),'Shop_CrateSide_Top':(214,162),
               'Shop_Barrel_1':(159,128),'Shop_Barrel_2':(204,116),'Shop_Flag_Red':(204,206)}
        if name in goods:
            x,y=goods[name]
            k=1.42
            q=u.Vector(x,y,.35+(p.z-.35)*k)
        else:
            k=1.62
            q=u.Vector(-163+(p.x+82)*k,191+(p.y-120)*k,.35+(p.z-.35)*k)
    elif name.startswith('Windmill_'):
        k=1.5
        q=u.Vector(-890+(p.x+360)*k,-1660+(p.y+630)*k,p.z)
    elif name.startswith('BlacksmithDeco_'):
        k=1.55
        q=u.Vector(1645+(p.x-652)*k,-231+(p.y+128)*k,p.z)
    elif kind.startswith('water'): k=1.65
    elif kind.startswith('tree_single'):
        k=2.28
        if name.endswith('_YardTree'):
            b=a.get_actor_bounds(False)[0]
            ox,oy=yards[(round(b.x),round(b.y))]
            q.x+=ox
            q.y+=oy
    pose(a,q,scale(s,k))

def clear_steps(actors):
    # Work in each facade's coordinates. The stair footprint is offset from the pivot.
    doors=[]
    for a in actors:
        if not isinstance(a,u.StaticMeshActor):continue
        kind=a.static_mesh_component.static_mesh.get_name()
        if kind not in buildings:continue
        spec={'building_home_A_red':(14,30,51,16),'building_home_B_red':(15,33,60,17),
              'building_tavern_red':(28,58,96,27),'building_church_red':(10,34,62,24)}.get(kind)
        if spec is None:continue
        x,y,end,w=spec
        t=math.radians(a.get_actor_rotation().yaw)
        k=buildings[kind]
        p=a.get_actor_location()
        doors.append((p.x,p.y,math.cos(t),math.sin(t),x*k,y*k,end*k,w*k))
    assert len(doors)==22
    def in_way(x,y,stone):
        if not stone and (math.hypot(x+695,y+1135)<49 or math.hypot(x+641,y+1123)<41):return True
        pad=0 if stone else 18
        for X,Y,c,s,offset,start,end,width in doors:
            dx=x-X
            dy=y-Y
            if abs(dx)>270 or abs(dy)>270:continue
            if abs(dx*c+dy*s-offset)<width+pad and start-8 < dy*c-dx*s < end+pad:
                return True
        return False
    moved=0
    for a in actors:
        if not isinstance(a,u.TownScenery):continue
        c=a.get_editor_property('pieces')
        kind=c.static_mesh.get_name()
        if not kind.startswith(('Paver','Herb','Petals','Chips')): continue
        stone=kind.startswith('Paver')
        keep=[]
        for i in range(c.get_instance_count()):
            t=c.get_instance_transform(i,True)
            p=t.translation
            if in_way(p.x,p.y,stone):
                moved+=1
                continue
            if not stone:t.scale3d=scale(t.scale3d,.77)
            keep.append(t)
        c.clear_instances()
        if keep:c.add_instances(keep,False,True,False)
    u.log('MEADOW cleared plants and paving under steps '+str(moved))

assert not lib.does_asset_exist(target),'Refuse to overwrite an existing preview'
w=load(base)
expected=count()
assert editor.save_map(w,target)
w=load(target)
actors=eas.get_all_level_actors()
addresses={a.get_actor_label()[:3]:a.get_actor_location() for a in actors if '_Home' in a.get_actor_label()}
yards={}
for a in actors:
    name=a.get_actor_label()
    if name.endswith('_YardTree'):
        c=addresses[name[:3]]
        b=a.get_actor_bounds(False)[0]
        yards[(round(b.x),round(b.y))]=((b.x-c.x)*.48,(b.y-c.y)*.48)
for a in actors:
    name=a.get_actor_label()
    if isinstance(a,u.StaticMeshActor):
        transform_static(a)
    elif isinstance(a,u.TownScenery):
        c=a.get_editor_property('pieces')
        kind=c.static_mesh.get_name()
        if name.startswith(('Timber_','Goods_','Garden_Fir')) or kind in ('Produce','Sheaf','Anvil'):
            move_group(c,kind,name)
        else:
            # Parent scaling preserves authored distances and avoids thousands of per-frame updates.
            s=a.get_actor_scale3d()
            p=a.get_actor_location()
            z=1.0 if kind=='Ripple' else 1.62 if name.startswith(('Plot_','Scatter_Grass','Scatter_Bloom','MeadowEdge_')) else S
            pose(a,scale(p,S,1),scale(s,S,z))
    elif isinstance(a,u.CameraActor):
        a.set_actor_location(scale(a.get_actor_location(),S),False,True)
assert not any(isinstance(a,u.PlayerStart) for a in actors)
assert count()==expected
clear_steps(actors)
expected=count()
for i,(x,y) in enumerate([(-695,-1135),(-641,-1123)]):
    start=eas.spawn_actor_from_class(u.PlayerStart,u.Vector(x,y,33),u.Rotator(pitch=0,yaw=-55,roll=0))
    start.set_actor_label('Avenue_H01_Start_'+str(i))
assert w.get_path_name().split('.')[0]==target
assert editor.save_map(w,target)
w=load(target)
assert count()==expected
colliders=[]
checks=Counter()
for a in eas.get_all_level_actors():
    name=a.get_actor_label()
    if isinstance(a,u.StaticMeshActor):
        kind=a.static_mesh_component.static_mesh.get_name()
        b,e=a.get_actor_bounds(False)
        colliders.append((name,kind,b.to_tuple(),e.to_tuple()))
        if kind in buildings:checks[kind]+=1
    if name.startswith('Timber_'):
        c=a.get_editor_property('pieces')
        k=c.static_mesh.get_name()
        for i in range(c.get_instance_count()):
            t=c.get_instance_transform(i,True)
            assert max(abs(v-skins[k]) for v in t.scale3d.to_tuple())<.001
assert sum(checks.values())==26 and set(checks)==set(buildings)
(Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))/'Terrain/AvenueBounds.json').write_text(json.dumps(colliders))
u.log('MEADOW verified '+target+' groups='+str(len(expected))+' structures='+str(sum(checks.values()))+' obstaclesSource='+str(len(colliders)))
