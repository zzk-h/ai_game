"""Import fishing art only. Run with UnrealEditor-Cmd after the two resident asset generators."""
from pathlib import Path
import unreal as u
src=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Saved/Terrain'
art='/Game/AITown/Art/Fishing'
lib=u.EditorAssetLibrary
mel=u.MaterialEditingLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
def asset(file,path):
    if not lib.does_asset_exist(art+'/'+path):
        task=u.AssetImportTask()
        task.filename=str(src/file)
        task.destination_path=art
        task.automated=True
        task.save=True
        task.replace_existing=False
        tools.import_asset_tasks([task])
    a=u.load_asset(art+'/'+path)
    assert a,path
    return a
tex=asset('Fishing/CatchPalette.png','CatchPalette')
tex.set_editor_property('mip_gen_settings',u.TextureMipGenSettings.TMGS_NO_MIPMAPS)
tex.set_editor_property('srgb',True)
assert lib.save_loaded_asset(tex,False)
if not lib.does_asset_exist(art+'/M_Catch'):
    m=tools.create_asset('M_Catch',art,u.Material,u.MaterialFactoryNew())
    m.set_editor_property('two_sided',True)
    base=mel.create_material_expression(m,u.MaterialExpressionTextureSample,-530,-60)
    base.set_editor_property('texture',tex)
    assert mel.connect_material_property(base,'RGB',u.MaterialProperty.MP_BASE_COLOR)
    mix=mel.create_material_expression(m,u.MaterialExpressionMultiply,-250,150)
    mix.set_editor_property('const_b',.17)
    assert mel.connect_material_expressions(base,'RGB',mix,'A')
    assert mel.connect_material_property(mix,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
    assert lib.save_loaded_asset(m,False)
mat=u.load_asset(art+'/M_Catch')
mat.set_editor_property('used_with_nanite',True)
assert lib.save_loaded_asset(mat,False)
for role in ('Farmer','Merchant'):
    model='Hands'+role
    hands=asset('../../Design/TownPlan/Characters/Models/'+model+'.glb',model+'/SkeletalMeshes/'+model)
    assert isinstance(hands,u.SkeletalMesh)
for name in ('CastMesh','CorkFloat','PondFish','PondTail','Spray','HandCord'):
    mesh=asset('Fishing/'+name+'.glb',name+'/StaticMeshes/'+name)
    mesh.set_material(0,mat)
    assert lib.save_loaded_asset(mesh,False)
    u.log('NET art '+name+' '+str(mesh.get_bounding_box()))
clip=asset('TownCastNet.glb','TownCastNet/SkeletalMeshes/TownCastNet_Anim')
u.log('NET cast duration '+str(clip.get_play_length()))
assert abs(clip.get_play_length()-10)<.01
