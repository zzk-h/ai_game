"""Copy Avenue, re-bake paths around doorways and repave without changing the floor."""
from pathlib import Path
from collections import defaultdict
import unreal as u
import json,math
src=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))/'Terrain'
art='/Game/AITown/Art/Paved'
base='/Game/AITown/Maps/Avenue_L_ToyTown_Meadow_v4'
target='/Game/AITown/Maps/Paved_Avenue_L_ToyTown_Meadow_v4'
lib=u.EditorAssetLibrary
editor=u.EditorLoadingAndSavingUtils
tools=u.AssetToolsHelpers.get_asset_tools()
mel=u.MaterialEditingLibrary
eas=u.get_editor_subsystem(u.EditorActorSubsystem)
plan=json.loads((src/'PavedLanes.json').read_text())
assert not lib.does_asset_exist(target)
def asset(name,ext,kind):
    path=art+'/'+name+('/StaticMeshes/'+name if ext=='glb' else '')
    if lib.does_asset_exist(path):return u.load_asset(path)
    task=u.AssetImportTask()
    task.filename=str(src/(name+'.'+ext))
    task.destination_path=art
    task.automated=True
    task.save=False
    task.replace_existing=False
    tools.import_asset_tasks([task])
    return next(o for o in task.get_objects() if isinstance(o,kind))
def land_material():
    if lib.does_asset_exist(art+'/MI_Lanes'):return u.load_asset(art+'/MI_Lanes')
    layers={}
    for slot,name,compression in [('LocalColor','PavedPigment',None),('LocalNormal','PavedRelief',u.TextureCompressionSettings.TC_NORMALMAP),
            ('OcclusionRoughnessCoverage','PavedSurface',u.TextureCompressionSettings.TC_MASKS)]:
        tex=asset(name,'png',u.Texture2D)
        for axis in ('address_x','address_y'):tex.set_editor_property(axis,u.TextureAddress.TA_CLAMP)
        if compression is not None:tex.set_editor_property('compression_settings',compression)
        tex.set_editor_property('srgb',compression is None)
        assert lib.save_loaded_asset(tex,False)
        layers[slot]=tex
    mi=tools.create_asset('MI_Lanes',art,u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi,u.load_asset('/Game/AITown/Art/ShopStudy/M_GroundPatch'))
    for param,texture in layers.items():
        assert mel.set_material_instance_texture_parameter_value(mi,param,texture)
    for key,val in [('MapToPatchRatio',1.),('ReliefStrength',.36)]:assert mel.set_material_instance_scalar_parameter_value(mi,key,val)
    assert lib.save_loaded_asset(mi,False)
    return mi
def load(path):
    w=editor.load_map(path)
    assert w.get_path_name().split('.')[0]==path
    return w

# Hash the entrances for quick queries over the complete set of planted instances.
index=defaultdict(list)
for x,y,X,Y,r in plan['bands']:
    for i in range(math.floor((x-42)/40),math.floor((x+42)/40)+1):
        for j in range(math.floor((y-42)/40),math.floor((y+42)/40)+1):
            index[i,j].append((x,y,X-x,Y-y,r))
def on_path(p,pad):
    a,b=p.x/2.65,p.y/2.65
    for x,y,v,w,r in index.get((math.floor(a/40),math.floor(b/40)),()):
        h=max(0,min(1,((a-x)*v+(b-y)*w)/max(v*v+w*w,.00001)))
        if (a-x-v*h)**2+(b-y-w*h)**2<(r+pad)**2:return True
    return False
mat=land_material()
limestone=u.load_asset('/Game/AITown/Art/Timber/M_Timber')
assert limestone
meshes={}
for name in plan['poses']:
    obj=asset(name,'glb',u.StaticMesh)
    obj.set_material(0,limestone)
    assert lib.save_loaded_asset(obj,False)
    meshes[name]=obj
w=load(base)
assert editor.save_map(w,target)
w=load(target)
actors={a.get_actor_label():a for a in eas.get_all_level_actors()}
actors['MeadowLand'].static_mesh_component.set_material(0,mat)
moves={'H11_YardTree':(380,-4),'H16_YardTree':(125,77),'BlacksmithDeco_Lumber':(-156,-18),'BlacksmithDeco_Bucket':(-162,-15)}
trees=[a for n,a in actors.items() if n.endswith('_YardTree')]
for label,(dx,dy) in moves.items():
    a=actors[label]
    p=a.get_actor_location()
    a.set_actor_location(u.Vector(p.x+dx,p.y+dy,p.z),False,True)
trimmed=relocated=removed=0
house_trees=[]
for a in trees:
    q=a.get_actor_bounds(False)[0]
    dx,dy=moves.get(a.get_actor_label(),(0,0))
    house_trees.append((q.x-dx,q.y-dy,q.x,q.y))
for label,a in actors.items():
    if not isinstance(a,u.TownScenery):continue
    c=a.get_editor_property('pieces')
    kind=c.static_mesh.get_name()
    count=c.get_instance_count()
    if kind.startswith('Paver'):
        removed+=count
        assert eas.destroy_actor(a)
    elif kind.startswith('Fir'):
        for i in range(count):
            t=c.get_instance_transform(i,True)
            p=t.translation
            for x,y,X,Y in house_trees:
                if math.hypot(p.x-x,p.y-y)<41:
                    t.translation=u.Vector(X,Y,p.z)
                    assert c.update_instance_transform(i,t,True,True,True)
                    relocated+=1
    elif kind.startswith(('Herb','Petals','Chips')):
        keep=[]
        pad=-3 if kind.startswith('Chips') else 3.8 if kind.startswith('Petals') else 1
        for i in range(count):
            t=c.get_instance_transform(i,True)
            if not on_path(t.translation,pad):keep.append(t)
        if len(keep)!=count:
            c.clear_instances()
            c.add_instances(keep,False,True,False)
            trimmed+=count-len(keep)
u.log('MEADOW replaced='+str(removed)+' trees='+str(relocated)+' trimmed='+str(trimmed))
assert relocated==len(house_trees)==10 and removed>0
for name,items in plan['poses'].items():
    a=eas.spawn_actor_from_class(u.TownScenery,u.Vector(0,0,0),u.Rotator())
    a.set_actor_label('Lane_'+name)
    a.set_folder_path('Avenue/Flagstones')
    c=a.get_editor_property('pieces')
    c.set_static_mesh(meshes[name])
    c.set_cast_shadow(False)
    c.add_instances([u.Transform(location=[x,y,z],rotation=u.Rotator(pitch=0,yaw=angle,roll=0),scale=[sx,sy,sz])
                      for x,y,z,angle,sx,sy,sz in items],False,True,False)
assert w.get_path_name().split('.')[0]==target and editor.save_map(w,target)
w=load(target)
info={}
bounds=[]
for a in eas.get_all_level_actors():
    if isinstance(a,u.TownScenery):
        c=a.get_editor_property('pieces')
        kind=c.static_mesh.get_name()
        assert not kind.startswith('Paver')
        if kind in meshes:info[kind]=c.get_instance_count()
    if isinstance(a,u.StaticMeshActor):
        b,e=a.get_actor_bounds(False)
        bounds.append((a.get_actor_label(),a.static_mesh_component.static_mesh.get_name(),b.to_tuple(),e.to_tuple()))
assert info=={k:len(v) for k,v in plan['poses'].items()}
(src/'PavedBounds.json').write_text(json.dumps(bounds))
u.log('MEADOW saved '+target+' flags='+str(sum(info.values())))
