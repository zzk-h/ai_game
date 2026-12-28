import unreal as u
from pathlib import Path

src=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))/'Saved/Terrain/TownSow.glb'
base='/Game/AITown/Art/Residents'
path=base+'/TownSow/SkeletalMeshes/TownSow_Anim'
if not u.EditorAssetLibrary.does_asset_exist(path):
    task=u.AssetImportTask()
    task.filename=str(src)
    task.destination_path=base
    task.automated=True
    task.replace_existing=False
    task.save=True
    u.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
clip=u.load_asset(path)
assert isinstance(clip,u.AnimSequence)
u.log('SOW imported '+clip.get_path_name()+' seconds='+str(clip.get_play_length()))
