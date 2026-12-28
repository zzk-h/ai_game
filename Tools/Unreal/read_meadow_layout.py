import unreal as u,json
from pathlib import Path
dest=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))/'Terrain'
dest.mkdir(parents=True, exist_ok=True)
w=u.EditorLoadingAndSavingUtils.load_map('/Game/AITown/Maps/L_ToyTown_Residential_v3')
u.log('V4 loaded '+w.get_path_name())
arr=[]
for a in u.get_editor_subsystem(u.EditorActorSubsystem).get_all_level_actors():
 if isinstance(a,u.StaticMeshActor):
    name=a.static_mesh_component.static_mesh.get_name()
    origin,half=a.get_actor_bounds(False)
    vec=lambda v:[round(t,3) for t in [v.x,v.y,v.z]]
    arr.append([a.get_actor_label(),name,vec(a.get_actor_location()),a.get_actor_rotation().yaw,vec(origin),vec(half)])
u.log("V4 count "+str(len(arr)))
(dest/'actors.json').write_text(json.dumps(arr),encoding='utf-8')
