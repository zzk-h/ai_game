"""Bake the full meadow instance, keep its comparison map, then light a separate copy."""
from pathlib import Path
import json
import unreal as u

src = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))/'Terrain'
art = '/Game/AITown/Art/Daylight'
maps = '/Game/AITown/Maps/'
suffix = 'L_ToyTown_Meadow_v4'
original = maps+suffix
comparison = maps+'Grassland_'+suffix
daylight = maps+'Sunlit_'+suffix
lib = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
mel = u.MaterialEditingLibrary
editor = u.EditorLoadingAndSavingUtils
eas = u.get_editor_subsystem(u.EditorActorSubsystem)

def load(path):
    world = editor.load_map(path)
    assert world.get_path_name().split('.')[0]==path
    return world

def clone(path,target):
    assert not lib.does_asset_exist(target), 'Existing map: '+target
    world = load(path)
    assert editor.save_map(world,target)
    return load(target)

def save(world,target):
    assert world.get_path_name().split('.')[0]==target and target in (comparison,daylight)
    assert editor.save_map(world,target)
    u.log('MEADOW saved '+target)

def texture(name,compression=None):
    if lib.does_asset_exist(art+'/'+name):
        return u.load_asset(art+'/'+name)
    task = u.AssetImportTask()
    task.filename = str(src/(name+'.png'))
    task.destination_path = art
    task.automated = True
    task.save = False
    task.replace_existing = False
    tools.import_asset_tasks([task])
    tex = next(o for o in task.get_objects() if isinstance(o,u.Texture2D))
    for axis in ('address_x','address_y'):
        tex.set_editor_property(axis,u.TextureAddress.TA_CLAMP)
    if compression is not None:
        tex.set_editor_property('compression_settings',compression)
    tex.set_editor_property('srgb',compression is None)
    assert lib.save_loaded_asset(tex,False)
    return tex

def build_grassland():
    assert not lib.does_asset_exist(comparison)
    parent = u.load_asset('/Game/AITown/Art/ShopStudy/M_GroundPatch')
    assert parent
    layers = {'LocalColor':texture('TownPigment'),
              'LocalNormal':texture('TownRelief',u.TextureCompressionSettings.TC_NORMALMAP),
              'OcclusionRoughnessCoverage':texture('TownSurface',u.TextureCompressionSettings.TC_MASKS)}
    mi = tools.create_asset('MI_TownMeadow',art,u.MaterialInstanceConstant,u.MaterialInstanceConstantFactoryNew())
    mel.set_material_instance_parent(mi,parent)
    for param,value in layers.items():
        assert mel.set_material_instance_texture_parameter_value(mi,param,value)
    for param,value in [('MapToPatchRatio',1.),('ReliefStrength',.36)]:
        assert mel.set_material_instance_scalar_parameter_value(mi,param,value)
    assert lib.save_loaded_asset(mi,False)
    placements = json.loads((src/'TownScatter.json').read_text())
    paths = json.loads((src/'assets.json').read_text())
    world = clone(original,comparison)
    world.get_world_settings().set_editor_property('default_game_mode',u.TownGameModeBase.static_class())
    ground, = [a for a in eas.get_all_level_actors() if a.get_actor_label()=='MeadowLand']
    ground.static_mesh_component.set_material(0,mi)
    for name,items in sorted(placements.items()):
        actor = eas.spawn_actor_from_class(u.TownScenery,u.Vector(0,0,0),u.Rotator())
        actor.set_actor_label('MeadowEdge_'+name)
        actor.set_folder_path('Meadow/MeadowEdge')
        c = actor.get_editor_property('pieces')
        mesh = u.load_asset(paths[name])
        assert mesh
        c.set_static_mesh(mesh)
        c.set_cast_shadow(name.startswith('Bloom') or name=='Grass2')
        c.add_instances([u.Transform(location=[x,y,z],rotation=u.Rotator(pitch=0,yaw=yaw,roll=0),
                                    scale=[s,s,s]) for x,y,z,yaw,s in items],False,True,False)
        assert c.get_instance_count()==len(items)
        u.log('MEADOW scatter '+name+' '+str(len(items)))
    save(world,comparison)

def light_town():
    world = clone(comparison,daylight)
    actors = eas.get_all_level_actors()
    sun, = [a for a in actors if isinstance(a,u.DirectionalLight)]
    sky, = [a for a in actors if isinstance(a,u.SkyLight)]
    ppv, = [a for a in actors if isinstance(a,u.PostProcessVolume) and a.get_editor_property('unbound')]
    sun.set_actor_rotation(u.Rotator(pitch=-43,yaw=-31,roll=0),False)
    key = sun.get_component_by_class(u.DirectionalLightComponent)
    key.set_editor_property('intensity',4.45)
    key.set_editor_property('light_color',u.Color(r=255,g=227,b=187,a=255))
    key.set_editor_property('light_source_angle',8.0)
    key.set_editor_property('specular_scale',.68)
    fill = sky.get_component_by_class(u.SkyLightComponent)
    fill.set_editor_property('intensity',3.45)
    fill.set_editor_property('light_color',u.Color(r=255,g=247,b=234,a=255))
    settings = ppv.get_editor_property('settings')
    for name,value in {
        'color_saturation':u.Vector4(.99,1.0,.99,1.0),
        'color_contrast':u.Vector4(1.02,1.015,1.,1.0),
        'color_gamma':u.Vector4(1.045,1.02,1.0,1.0),
        'auto_exposure_bias':.12,
        'bloom_intensity':.14,
        'vignette_intensity':.11,
        'motion_blur_amount':0.,
        'ambient_occlusion_intensity':.78,
        'ambient_occlusion_radius':28.,
    }.items():
        settings.set_editor_property('override_'+name,True)
        settings.set_editor_property(name,value)
    ppv.set_editor_property('settings',settings)
    save(world,daylight)
    for path in (comparison,daylight):
        check = load(path)
        actors = eas.get_all_level_actors()
        ground, = [a for a in actors if a.get_actor_label()=='MeadowLand']
        assert ground.static_mesh_component.get_material(0).get_name()=='MI_TownMeadow'
        sun, = [a for a in actors if isinstance(a,u.DirectionalLight)]
        rgb = sun.get_component_by_class(u.DirectionalLightComponent).get_editor_property('light_color')
        if path==daylight:
            assert (rgb.r,rgb.g,rgb.b)==(255,227,187)
        u.log('MEADOW verified '+path+' sun='+str(sun.get_actor_rotation())+' '+str(rgb))

assert not lib.does_asset_exist(daylight)
if not lib.does_asset_exist(comparison):
    build_grassland()
light_town()
