"""Build Meadow v4 as a separate map. Do not run the destructive v3 scene generator."""
from pathlib import Path
import unreal as u
import json

src=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))/'Terrain'
old='/Game/AITown/Maps/L_ToyTown_Residential_v3'
new='/Game/AITown/Maps/L_ToyTown_Meadow_v4'
editor=u.EditorLoadingAndSavingUtils
eas=u.get_editor_subsystem(u.EditorActorSubsystem)
assets={k:u.load_asset(v) for k,v in json.loads((src/'assets.json').read_text()).items()}
placements=json.loads((src/'placements.json').read_text())
strips=json.loads((src/'bank.json').read_text())
assert all(assets.values()) and set(assets)==set(placements)|{'MeadowLand','MeadowLake'}
assert not u.EditorAssetLibrary.does_asset_exist(new),'v4 already exists, refusing to overwrite'
world=editor.load_map(old)
assert world.get_path_name().split('.')[0]==old
u.log('MEADOW original '+world.get_path_name())
# Work on an independent package before changing any level actors.
if not editor.save_map(world,new):raise RuntimeError('save as failed')
world=editor.load_map(new)
assert world.get_path_name().split('.')[0]==new
u.log('MEADOW editing '+world.get_path_name())
remove=[]
for actor in eas.get_all_level_actors():
    if not isinstance(actor,u.StaticMeshActor): continue
    n=actor.static_mesh_component.static_mesh.get_name()
    if n.startswith('hex_') or n=='building_grain': remove.append(actor)
assert len(remove)==191,len(remove)
eas.destroy_actors(remove)
def put(mesh,label,location,folder):
    actor=eas.spawn_actor_from_class(u.StaticMeshActor,u.Vector(*location),u.Rotator())
    if not actor: raise RuntimeError('static actor creation failed')
    actor.static_mesh_component.set_static_mesh(mesh)
    actor.set_actor_label(label)
    actor.set_folder_path('Meadow/'+folder)
    actor.static_mesh_component.set_collision_enabled(u.CollisionEnabled.NO_COLLISION)
    return actor

for name in ['MeadowLand','MeadowLake']:
    a=put(assets[name],name,[0,0,0],'Ground')
    a.static_mesh_component.set_cast_shadow(False)
    u.log('MEADOW actual bounds '+name+' '+str(a.get_actor_bounds(False)))
for name,items in placements.items():
    s=eas.spawn_actor_from_class(u.TownScenery,u.Vector(0,0,0),u.Rotator())
    s.set_actor_label('Scatter_'+name)
    s.set_folder_path('Meadow/Details')
    c=s.get_editor_property('pieces')
    c.set_static_mesh(assets[name])
    c.set_cast_shadow(not name.startswith(('Ripple','Gravel')))
    transforms=[u.Transform(location=[x,y,z],rotation=u.Rotator(pitch=0,yaw=yaw,roll=0),scale=[sc,sc,sc])
        for x,y,z,yaw,sc in items]
    c.add_instances(transforms,False,True,False)
    assert c.get_instance_count()==len(items)
    u.log('MEADOW placed '+name+' x'+str(len(items)))

cube=u.load_asset('/Engine/BasicShapes/Cube')
for i,(x,y,w,h) in enumerate(strips):
    a=put(cube,'Shoreline_'+str(i),[x,y,-22],'Navigation')
    a.set_actor_scale3d(u.Vector(w/100,h/100,.1))
    a.set_editor_property('tags',['MeadowWaterBlock'])
    a.set_actor_hidden_in_game(True)
    a.static_mesh_component.set_visibility(False)
    a.static_mesh_component.set_cast_shadow(False)
assert world.get_path_name().split('.')[0]==new
if not editor.save_map(world,new): raise RuntimeError('save v4 failed')
u.log('MEADOW saved '+new+' water strips='+str(len(strips)))
