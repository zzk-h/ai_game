"""Build a shop-only study from v4. Never write back to the source map or its art."""
from pathlib import Path
import json
import unreal as u

src = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))/'Terrain'
art = '/Game/AITown/Art/ShopStudy'
old = '/Game/AITown/Maps/L_ToyTown_Meadow_v4'
new = '/Game/AITown/Maps/GrassStudy_L_ToyTown_Meadow_v4'
lib = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
mel = u.MaterialEditingLibrary
editor = u.EditorLoadingAndSavingUtils
eas = u.get_editor_subsystem(u.EditorActorSubsystem)
assert not lib.does_asset_exist(new), 'Refusing to replace an existing study'
def texture(name,compression=None):
    path = art+'/'+name
    if lib.does_asset_exist(path):
        return u.load_asset(path)
    task = u.AssetImportTask()
    task.filename = str(src/(name+'.png'))
    task.destination_path = art
    task.automated = True
    task.save = False
    task.replace_existing = False
    tools.import_asset_tasks([task])
    obj = next(x for x in task.get_objects() if isinstance(x,u.Texture2D))
    obj.set_editor_property('address_x',u.TextureAddress.TA_CLAMP)
    obj.set_editor_property('address_y',u.TextureAddress.TA_CLAMP)
    if compression is not None:
        obj.set_editor_property('compression_settings',compression)
    obj.set_editor_property('srgb',compression is None)
    assert lib.save_loaded_asset(obj,False)
    return obj

base = u.load_asset('/Game/AITown/Art/Meadow/Textures/MeadowAlbedo')
pigment = texture('ShopPigment')
relief = texture('ShopRelief',u.TextureCompressionSettings.TC_NORMALMAP)
surface = texture('ShopSurface',u.TextureCompressionSettings.TC_MASKS)
assert base and pigment and relief and surface

def create(name,kind,factory):
    if lib.does_asset_exist(art+'/'+name):
        return u.load_asset(art+'/'+name)
    return tools.create_asset(name,art,kind,factory())

m = create('M_GroundPatch',u.Material,u.MaterialFactoryNew)
mel.delete_all_material_expressions(m)
m.set_editor_property('used_with_nanite',True)
def node(kind,x,y,**props):
    expr = mel.create_material_expression(m,getattr(u,'MaterialExpression'+kind),x,y)
    for k,v in props.items():
        expr.set_editor_property(k,v)
    return expr

def link(a,b,pin,channel=''):
    assert mel.connect_material_expressions(a,channel,b,pin), (str(a),channel,pin)
def output(a,prop,channel=''):
    assert mel.connect_material_property(a,channel,getattr(u.MaterialProperty,'MP_'+prop)),prop

def scale(name,val,x,y):
    return node('ScalarParameter',x,y,parameter_name=name,default_value=val)

# Centered patch UV. The three parameter textures must use clamped sampling.
uv = node('TextureCoordinate',-1680,260)
center = node('Subtract',-1480,260,const_b=.5)
link(uv,center,'A')
mul = node('Multiply',-1260,260)
link(center,mul,'A')
link(scale('MapToPatchRatio',5.,-1510,460),mul,'B')
local = node('Add',-1060,260,const_b=.5)
link(mul,local,'A')
def param(name,tex,y,sampler='COLOR',patch=True):
    expr = node('TextureSampleParameter2D',-820,y,texture=tex,parameter_name=name,
                sampler_type=getattr(u.MaterialSamplerType,'SAMPLERTYPE_'+sampler))
    if patch: link(local,expr,'UVs')
    return expr

original = param('OriginalColor',base,-580,patch=False)
paint = param('LocalColor',pigment,-220)
maps = param('OcclusionRoughnessCoverage',surface,150,'MASKS')
normal = param('LocalNormal',relief,540,'NORMAL')
tone = node('Multiply',-470,-185)
link(paint,tone,'A','RGB')
link(scale('PigmentGain',1.,-540,0),tone,'B')
blend = node('LinearInterpolate',-215,-200)
link(original,blend,'A','RGB')
link(tone,blend,'B')
link(maps,blend,'Alpha','B')
output(blend,'BASE_COLOR')
output(maps,'ROUGHNESS','G')
output(maps,'AMBIENT_OCCLUSION','R')
strength = node('LinearInterpolate',-240,535)
link(node('Constant3Vector',-500,520,constant=u.LinearColor(0.,0.,1.,1.)),strength,'A')
link(normal,strength,'B','RGB')
link(scale('ReliefStrength',.5,-490,740),strength,'Alpha')
output(strength,'NORMAL')
assert lib.save_loaded_asset(m,False)
mi = create('MI_ShopGrass',u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew)
mel.set_material_instance_parent(mi,m)
assert mel.set_material_instance_scalar_parameter_value(mi,'ReliefStrength',.36)
assert lib.save_loaded_asset(mi,False)
u.log('MEADOW master and instance saved')

placements = json.loads((src/'ShopScatter.json').read_text())
paths = json.loads((src/'assets.json').read_text())
meshes = {k:u.load_asset(paths[k]) for k in placements}
assert all(meshes.values())
world = editor.load_map(old)
assert world.get_path_name().split('.')[0]==old
assert editor.save_map(world,new)
world = editor.load_map(new)
assert world.get_path_name().split('.')[0]==new
world.get_world_settings().set_editor_property('default_game_mode',u.TownGameModeBase.static_class())
ground, = [a for a in eas.get_all_level_actors() if a.get_actor_label()=='MeadowLand']
ground.static_mesh_component.set_material(0,mi)
for name,items in placements.items():
    actor = eas.spawn_actor_from_class(u.TownScenery,u.Vector(0,0,0),u.Rotator())
    actor.set_actor_label('Shop_'+name)
    actor.set_folder_path('Meadow/ShopStudy')
    c = actor.get_editor_property('pieces')
    c.set_static_mesh(meshes[name])
    c.set_cast_shadow(name.startswith('Bloom') or name=='Grass2')
    c.add_instances([u.Transform(location=[x,y,z],rotation=u.Rotator(pitch=0,yaw=yaw,roll=0),
                                scale=[s,s,s]) for x,y,z,yaw,s in items],False,True,False)
    assert c.get_instance_count()==len(items)
    u.log('MEADOW study '+name+' '+str(c.get_instance_count()))
assert world.get_path_name().split('.')[0]==new
assert editor.save_map(world,new)
u.log('MEADOW saved '+new)
