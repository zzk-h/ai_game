"""Import Timber into a new preview. Only the visible skins change, never original TownWalkMap bounds."""
from pathlib import Path
from collections import defaultdict
import unreal as u
project=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
root=project/'Saved/Terrain/Timber'
eas=u.get_editor_subsystem(u.EditorActorSubsystem)
lib=u.EditorAssetLibrary
editor=u.EditorLoadingAndSavingUtils
mel=u.MaterialEditingLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
base='/Game/AITown/Maps/Farm_L_ToyTown_Meadow_v4'
target='/Game/AITown/Maps/Timber_L_ToyTown_Meadow_v4'
art='/Game/AITown/Art/Timber'
pairs={'building_home_A_red':('Cottage','CottageGarden'),'building_home_B_red':('BalconyHouse','BalconyFlowers'),
       'building_church_red':('WatchHouse','WatchInsignia'),'building_tavern_red':('Grocer','GrocerGoods')}
assert not lib.does_asset_exist(target), 'Timber preview already exists'
def asset(name,ext,kind):
    path=art+'/'+name+('/StaticMeshes/'+name if ext=='glb' else '')
    if lib.does_asset_exist(path): return u.load_asset(path)
    t=u.AssetImportTask()
    t.filename=str(root/(name+'.'+ext))
    t.destination_path=art
    t.save=False
    t.automated=True
    t.replace_existing=False
    tools.import_asset_tasks([t])
    return next(o for o in t.get_objects() if isinstance(o,kind))
def paint():
    if lib.does_asset_exist(art+'/M_Timber'): return u.load_asset(art+'/M_Timber')
    m=tools.create_asset('M_Timber',art,u.Material,u.MaterialFactoryNew())
    m.set_editor_property('used_with_instanced_static_meshes',True)
    m.set_editor_property('used_with_nanite',True)
    def sample(name,mask,y):
        tex=asset(name,'png',u.Texture2D)
        tex.set_editor_property('srgb',not mask)
        if mask: tex.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_MASKS)
        assert lib.save_loaded_asset(tex,False)
        s=mel.create_material_expression(m,u.MaterialExpressionTextureSample,-690,y)
        s.set_editor_property('texture',tex)
        if mask: s.set_editor_property('sampler_type',u.MaterialSamplerType.SAMPLERTYPE_MASKS)
        return s
    color=sample('TimberColor',False,-220)
    packed=sample('TimberFinish',True,160)
    assert mel.connect_material_property(color,'RGB',u.MaterialProperty.MP_BASE_COLOR)
    assert mel.connect_material_property(packed,'R',u.MaterialProperty.MP_ROUGHNESS)
    assert mel.connect_material_property(packed,'G',u.MaterialProperty.MP_METALLIC)
    glow=mel.create_material_expression(m,u.MaterialExpressionMultiply,-275,20)
    assert mel.connect_material_expressions(color,'RGB',glow,'A')
    assert mel.connect_material_expressions(packed,'B',glow,'B')
    assert mel.connect_material_property(glow,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
    assert lib.save_loaded_asset(m,False)
    return m
def load(path):
    world=editor.load_map(path)
    assert world.get_path_name().split('.')[0]==path
    return world
def bounds():
    return {a.get_actor_label():(a.static_mesh_component.static_mesh.get_name(),str(a.get_actor_location().to_tuple()),
        tuple(round(f,3) for v in a.get_actor_bounds(False) for f in (v.x,v.y,v.z)))
        for a in eas.get_all_level_actors() if isinstance(a,u.StaticMeshActor)}
def scenery():
    return {a.get_actor_label():(a.get_editor_property('pieces').static_mesh.get_name(),a.get_editor_property('pieces').get_instance_count())
        for a in eas.get_all_level_actors() if isinstance(a,u.TownScenery)}
def move_basket():
    # The old tavern's approach is now the shop's right-hand stairway.
    a=next(a for a in eas.get_all_level_actors() if a.get_actor_label()=='Garden_Produce')
    c=a.get_editor_property('pieces')
    assert c.static_mesh.get_name()=='Produce' and c.get_instance_count()==1
    old_pose=c.get_instance_transform(0,True)
    p=old_pose.translation
    assert abs(p.x-52)<.1 and abs(p.y-113)<.1
    old_pose.translation=u.Vector(-30,101,p.z)
    assert c.update_instance_transform(0,old_pose,True,True,True)

# Local positions based on the two shop stacks. Leave shell collision and paths unchanged.
def shop_goods(w,mat):
    pos={
        'PineCrate':[(90,118,.35,1,12),(124,94,.35,.92,-9)],
        'AppleTray':[(90,118,25.35,1,-3)],
        'LinenTray':[(124,94,23.35,.98,4)],
        'OakCask':[(91,76,.35,1.04,0),(116,65,.35,.91,26)],
        'MarketPennant':[(115,120,.35,1,-14)]}
    assert w.get_path_name().split('.')[0]==target
    labels={a.get_actor_label():a for a in eas.get_all_level_actors()}
    assert all('Goods_'+name not in labels for name in pos)
    old_names=('Shop_CrateStack_Base','Shop_CrateStack_Top','Shop_CrateSide_Base','Shop_CrateSide_Top',
               'Shop_Barrel_1','Shop_Barrel_2','Shop_Flag_Red')
    for label in old_names:
        a=labels[label]
        c=a.static_mesh_component
        assert c.static_mesh.get_name().startswith(('crate_','barrel','flag_red'))
        a.set_actor_hidden_in_game(True)
        c.set_visibility(False)
        c.set_cast_shadow(False)
        a.set_folder_path('Timber/Navigation/Shop')
    for name,poses in pos.items():
        mesh=asset(name,'glb',u.StaticMesh)
        mesh.set_material(0,mat)
        assert lib.save_loaded_asset(mesh,False)
        a=eas.spawn_actor_from_class(u.TownScenery,u.Vector(0,0,0),u.Rotator())
        a.set_actor_label('Goods_'+name)
        a.set_folder_path('Timber/Shop')
        c=a.get_editor_property('pieces')
        c.set_static_mesh(mesh)
        c.set_cast_shadow(True)
        c.add_instances([u.Transform(location=[x,y,z],rotation=u.Rotator(pitch=0,roll=0,yaw=angle),
            scale=[scale]*3) for x,y,z,scale,angle in poses],False,True,False)
        assert c.get_instance_count()==len(poses)
    return {'Goods_'+name:(name,len(poses)) for name,poses in pos.items()}

mat=paint()
meshes={}
for pair in pairs.values():
    for name in pair:
        mesh=asset(name,'glb',u.StaticMesh)
        mesh.set_material(0,mat)
        assert lib.save_loaded_asset(mesh,False)
        meshes[name]=mesh
        u.log('MEADOW mesh '+name+' '+str(mesh.get_bounds()))
w=load(base)
original=bounds()
old=scenery()
assert editor.save_map(w,target)
w=load(target)
assert bounds()==original
move_basket()
groups=defaultdict(list)
for a in eas.get_all_level_actors():
    if isinstance(a,u.PlayerStart) and a.get_actor_label()=='FarmPreviewStart':
        assert eas.destroy_actor(a)
        continue
    if not isinstance(a,u.StaticMeshActor):continue
    c=a.static_mesh_component
    key=c.static_mesh.get_name()
    if key not in pairs: continue
    p=a.get_actor_location()
    yaw=a.get_actor_rotation().yaw
    a.set_actor_hidden_in_game(True)
    c.set_visibility(False)
    c.set_cast_shadow(False)
    a.set_folder_path('Timber/Navigation')
    for name in pairs[key]:
        groups[name].append(u.Transform(location=[p.x,p.y,p.z],rotation=u.Rotator(pitch=0,roll=0,yaw=yaw),scale=[1,1,1]))
assert {name:len(g) for name,g in groups.items()}=={n:count for pair,count in zip(pairs.values(),[10,10,1,1]) for n in pair}
for name,g in groups.items():
    a=eas.spawn_actor_from_class(u.TownScenery,u.Vector(0,0,0),u.Rotator())
    a.set_actor_label('Timber_'+name)
    a.set_folder_path('Timber/Buildings' if any(name==v[0] for v in pairs.values()) else 'Timber/Furnishings')
    c=a.get_editor_property('pieces')
    c.set_static_mesh(meshes[name])
    c.set_cast_shadow(True)
    c.add_instances(g,False,True,False)
    assert c.get_instance_count()==len(g)
extras=shop_goods(w,mat)
assert w.get_path_name().split('.')[0]==target and bounds()==original
assert editor.save_map(w,target)
w=load(target)
assert bounds()==original
assert scenery()==dict(old,**extras,**{'Timber_'+name:(name,len(g)) for name,g in groups.items()})
goods=next(a for a in eas.get_all_level_actors() if a.get_actor_label()=='Garden_Produce')
pos=goods.get_editor_property('pieces').get_instance_transform(0,True).translation
assert abs(pos.x+30)<.1 and abs(pos.y-101)<.1
assert not any(isinstance(a,u.PlayerStart) for a in eas.get_all_level_actors())
u.log('MEADOW saved '+target+' bounds='+str(len(original))+' previousGroups='+str(len(old))+' new='+str({n:len(g) for n,g in groups.items()}))
