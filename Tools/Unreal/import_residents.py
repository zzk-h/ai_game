"""Import only the new character meshes, retaining the two original animation sources."""
import unreal as u
from pathlib import Path

base='/Game/AITown/Art/Residents'
src=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Design/TownPlan/Characters/Models'
lib=u.EditorAssetLibrary
rigs=[u.load_asset('/Game/AITown/Art/KayKit/Adventurers/'+name+'/SkeletalMeshes/'+name+'_Skeleton')
      for name in ('TownFarmer','TownTraveler')]
assert all(rigs)
def shared_fabric():
    path=base+'/M_ResidentFabric'
    if lib.does_asset_exist(path):
        return u.load_asset(path)
    mel=u.MaterialEditingLibrary
    m=u.AssetToolsHelpers.get_asset_tools().create_asset('M_ResidentFabric',base,u.Material,u.MaterialFactoryNew())
    m.set_editor_property('used_with_skeletal_mesh',True)
    dye=mel.create_material_expression(m,u.MaterialExpressionTextureSample,-620,-100)
    # Every character uses the same atlas. Keep the colour response consistent under broad hats.
    dye.set_editor_property('texture',u.load_asset(base+'/VillagerFarmer/Textures/VillagerFarmerDye'))
    assert mel.connect_material_property(dye,'RGB',u.MaterialProperty.MP_BASE_COLOR)
    gain=mel.create_material_expression(m,u.MaterialExpressionScalarParameter,-620,220)
    gain.set_editor_property('parameter_name','ShadeFill')
    gain.set_editor_property('default_value',.165)
    fill=mel.create_material_expression(m,u.MaterialExpressionMultiply,-280,120)
    assert mel.connect_material_expressions(dye,'RGB',fill,'A')
    assert mel.connect_material_expressions(gain,'',fill,'B')
    assert mel.connect_material_property(fill,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
    rough=mel.create_material_expression(m,u.MaterialExpressionConstant,-270,-230)
    rough.set_editor_property('r',.73)
    assert mel.connect_material_property(rough,'',u.MaterialProperty.MP_ROUGHNESS)
    assert lib.save_loaded_asset(m,False)
    return m

for role in ['Farmer','Fisher','Merchant','Officer','Bandit']:
    name='Villager'+role
    dest=base+'/'+name
    if not lib.does_asset_exist(dest+'/SkeletalMeshes/'+name):
        task=u.AssetImportTask()
        task.filename=str(src/(name+'.glb'))
        task.destination_path=base
        task.automated=True
        task.replace_existing=False
        task.save=True
        u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    mesh=u.load_asset(dest+'/SkeletalMeshes/'+name)
    assert isinstance(mesh,u.SkeletalMesh)
    sk=mesh.get_editor_property('skeleton')
    assert sk.get_path_name().startswith(dest+'/')
    sk.set_editor_property('compatible_skeletons',rigs)
    assert lib.save_loaded_asset(sk,False)
    slots=mesh.get_editor_property('materials')
    assert len(slots)==1
    slot=slots[0].copy()
    slot.set_editor_property('material_interface',shared_fabric())
    mesh.set_editor_property('materials',[slot])
    assert lib.save_loaded_asset(mesh,False)
    u.log('HERO '+mesh.get_path_name()+' '+str(mesh.get_bounds())+' clips='+str(sk.get_editor_property('compatible_skeletons')))
