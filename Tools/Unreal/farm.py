"""Make the Golden Farm preview, preserving the Atelier level and its collision actors.
Use -FarmRefresh only on this preview to apply changed seed/plot data in the editor.
"""
import unreal as u
import json
from pathlib import Path
from collections import Counter

project=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
src=project/'Saved/Terrain/Farm'
data=project/'Design/TownPlan'
lib=u.EditorAssetLibrary
mel=u.MaterialEditingLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
editor=u.EditorLoadingAndSavingUtils
eas=u.get_editor_subsystem(u.EditorActorSubsystem)
art='/Game/AITown/Art/Farm'
old='/Game/AITown/Maps/Atelier_L_ToyTown_Meadow_v4'
target='/Game/AITown/Maps/Farm_L_ToyTown_Meadow_v4'
refresh='-FarmRefresh' in u.SystemLibrary.get_command_line()
def read(path):
    return json.loads(path.read_text(encoding='utf-8-sig'))
seed_types=read(data/'FarmSeeds.json')['seeds']
records=read(data/'FarmPlantings.json')
plots=read(src/'plots.json')
keys=read(data/'TownLayout_ResidentialDraft_v3.json')['farmland']['crop_keys']
assert set(records)<=set(plots)==set(keys) and all(plots.values())
assert lib.does_asset_exist(target)==refresh, 'Refuse to overwrite preview without explicit refresh'
stage_names=('sowing','growing','maturing')
for spec in seed_types.values():
    assert set(spec['stages'])==set(stage_names)
def lookup(key):
    if key not in records: return None
    seed,stage=records[key]
    return seed_types[seed]['stages'][stage]['model']
for key in keys: lookup(key)

def asset(name,ext,kind):
    path=art+'/'+name
    if ext=='glb': path+='/StaticMeshes/'+name
    if lib.does_asset_exist(path): return u.load_asset(path)
    task=u.AssetImportTask()
    task.filename=str(src/(name+'.'+ext))
    task.destination_path=art
    task.automated=True
    task.save=False
    task.replace_existing=False
    tools.import_asset_tasks([task])
    obj=next(x for x in task.get_objects() if isinstance(x,kind))
    assert obj.get_path_name().split('.')[0]==path
    return obj

def material(name,crop):
    if lib.does_asset_exist(art+'/M_'+name): return u.load_asset(art+'/M_'+name)
    tex=asset(name,'png',u.Texture2D)
    tex.set_editor_property('srgb',True)
    if crop: tex.set_editor_property('mip_gen_settings',u.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    assert lib.save_loaded_asset(tex,False)
    m=tools.create_asset('M_'+name,art,u.Material,u.MaterialFactoryNew())
    m.set_editor_property('two_sided',crop)
    m.set_editor_property('used_with_instanced_static_meshes',True)
    m.set_editor_property('used_with_nanite',True)
    color=mel.create_material_expression(m,u.MaterialExpressionTextureSample,-520,-40)
    color.set_editor_property('texture',tex)
    assert mel.connect_material_property(color,'RGB',u.MaterialProperty.MP_BASE_COLOR)
    rough=mel.create_material_expression(m,u.MaterialExpressionConstant,-230,200)
    rough.set_editor_property('r',.85 if crop else .92)
    assert mel.connect_material_property(rough,'',u.MaterialProperty.MP_ROUGHNESS)
    if crop:
        glow=mel.create_material_expression(m,u.MaterialExpressionMultiply,-220,0)
        glow.set_editor_property('const_b',.27)
        assert mel.connect_material_expressions(color,'RGB',glow,'A')
        assert mel.connect_material_property(glow,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
    assert lib.save_loaded_asset(m,False)
    return m

def mesh(name,mat):
    obj=asset(name,'glb',u.StaticMesh)
    if obj.get_material(0)!=mat:
        obj.set_material(0,mat)
        assert lib.save_loaded_asset(obj,False)
    return obj

plant_mat=material('CropColor',True)
beds=mesh('FieldBeds',material('FieldSoil',False))
models={s['model']:mesh(s['model'],plant_mat) for spec in seed_types.values() for s in spec['stages'].values()}
def load(path):
    w=editor.load_map(path)
    assert w.get_path_name().split('.')[0]==path
    return w
def bounds():
    return {a.get_actor_label():(a.static_mesh_component.static_mesh.get_name(),str(a.get_actor_location().to_tuple()),
        tuple(round(f,3) for v in a.get_actor_bounds(False) for f in (v.x,v.y,v.z)))
        for a in eas.get_all_level_actors() if isinstance(a,u.StaticMeshActor)}
def display(name,model,poses):
    a=eas.spawn_actor_from_class(u.TownScenery,u.Vector(0,0,0),u.Rotator())
    a.set_actor_label(name)
    a.set_folder_path('Farm/Plantings' if name.startswith('Plot_') else 'Farm')
    c=a.get_editor_property('pieces')
    c.set_static_mesh(model)
    c.set_cast_shadow(name!='FieldBeds')
    c.add_instances([u.Transform(location=[x,y,z],rotation=u.Rotator(pitch=0,yaw=yaw,roll=0),scale=[s,s,s])
        for x,y,z,yaw,s in poses],False,True,False)
    assert c.get_instance_count()==len(poses)
    return a

w=load(old)
original=bounds()
if not refresh: assert editor.save_map(w,target)
w=load(target)
if not refresh:
    wheat,=[a for a in eas.get_all_level_actors() if a.get_actor_label()=='Scatter_Wheat']
    assert wheat.get_editor_property('pieces').get_instance_count()==2513
    assert eas.destroy_actor(wheat)
    display('FieldBeds',beds,[(0,0,0,0,1)])
    # Local demo only. The unmodified Atelier map spawns by the store.
    assert not any(isinstance(a,u.PlayerStart) for a in eas.get_all_level_actors())
    start=eas.spawn_actor_from_class(u.PlayerStart,u.Vector(-101,-777,33),u.Rotator(pitch=0,yaw=54,roll=0))
    start.set_actor_label('FarmPreviewStart')
else:
    for a in eas.get_all_level_actors():
        if isinstance(a,u.TownScenery) and 'FarmPlanting' in map(str,a.get_editor_property('tags')):
            assert eas.destroy_actor(a)
for key in keys:
    name=lookup(key)
    if not name: continue
    seed,stage=records[key]
    a=display('Plot_'+key.replace(',','_'),models[name],plots[key])
    a.set_editor_property('tags',['FarmPlanting','Plot='+key,'Seed='+seed,'Stage='+stage])
assert w.get_path_name().split('.')[0]==target and original==bounds()
assert editor.save_map(w,target)
w=load(target)
assert original==bounds()
labels={a.get_actor_label():a for a in eas.get_all_level_actors()}
for key in keys:
    a=labels.get('Plot_'+key.replace(',','_'))
    if key not in records:
        assert a is None
        continue
    c=a.get_editor_property('pieces')
    assert c.static_mesh.get_name()==lookup(key) and c.get_instance_count()==len(plots[key])
assert 'Scatter_Wheat' not in labels
u.log('MEADOW saved '+target+' bounds='+str(len(original))+' crops='+str(Counter(map(lookup,keys))))
