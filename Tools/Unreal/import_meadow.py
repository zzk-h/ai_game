"""UE editor commandlet. Import only into the dedicated V4 art folder."""
from pathlib import Path
import unreal as u
import json

root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
src=root/'Saved/Terrain'
art='/Game/AITown/Art/Meadow'
lib=u.EditorAssetLibrary
tools=u.AssetToolsHelpers.get_asset_tools()
mel=u.MaterialEditingLibrary

def load_file(name,ext,kind):
    directory=art+('/Models' if ext=='glb' else '/Textures')
    old=directory+'/'+name
    if ext=='glb':
        old+='/StaticMeshes/'+name
    if lib.does_asset_exist(old):
        return u.load_asset(old)
    task=u.AssetImportTask()
    task.filename=str(src/(name+'.'+ext))
    task.destination_path=directory
    task.automated=True
    task.save=False
    task.replace_existing=False
    tools.import_asset_tasks([task])
    result=next((o for o in task.get_objects() if isinstance(o,kind)),None)
    if not result: raise RuntimeError(name+' import failed')
    if result.get_path_name().split('.')[0]!=old:
        u.log("MEADOW asset path "+result.get_path_name())
    return result

def mat(name,rough,twosided=False):
    texture=load_file(name,'png',u.Texture2D)
    texture.set_editor_property('srgb',True)
    if name=='MeadowPalette':
        texture.set_editor_property('mip_gen_settings',u.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    lib.save_loaded_asset(texture,False)
    base=art+'/Materials'
    path=base+'/M_'+name
    m=u.load_asset(path) if lib.does_asset_exist(path) else tools.create_asset('M_'+name,base,u.Material,u.MaterialFactoryNew())
    mel.delete_all_material_expressions(m)
    m.set_editor_property('two_sided',twosided)
    m.set_editor_property('used_with_nanite',True)
    if twosided: m.set_editor_property('used_with_instanced_static_meshes',True)
    color=mel.create_material_expression(m,u.MaterialExpressionTextureSample,-470,-100)
    color.set_editor_property('texture',texture)
    mel.connect_material_property(color,'RGB',u.MaterialProperty.MP_BASE_COLOR)
    gloss=mel.create_material_expression(m,u.MaterialExpressionConstant,-240,190)
    gloss.set_editor_property('r',rough)
    mel.connect_material_property(gloss,'',u.MaterialProperty.MP_ROUGHNESS)
    # Save the graph in headless mode. The first rendered client builds the shaders.
    lib.save_loaded_asset(m,False)
    return m

materials={'MeadowLand':mat('MeadowAlbedo',.9),'MeadowLake':mat('LakeAlbedo',.23)}
palette=mat('MeadowPalette',.82,True)
paths={}
for name in ['MeadowLake','MeadowLand']+sorted(json.loads((src/'placements.json').read_text())):
    mesh=load_file(name,'glb',u.StaticMesh)
    mesh.set_material(0,materials.get(name,palette))
    lib.save_loaded_asset(mesh,False)
    paths[name]=mesh.get_path_name()
    u.log('MEADOW '+name+' '+str(mesh.get_bounds())+' '+str(mesh.get_num_lods()))
(src/'assets.json').write_text(json.dumps(paths,indent=2))
u.log('MEADOW completed '+str(len(paths)))
