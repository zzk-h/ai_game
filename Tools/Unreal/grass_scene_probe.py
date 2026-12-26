# -*- coding: utf-8 -*-
"""Read-only scene probe used while planning the small P12 meadow sample (never saves the map).

Run:  UnrealEditor-Cmd.exe D:\ai_game\AITown.uproject -run=pythonscript -script=Tools/Unreal/grass_scene_probe.py -unattended -nosplash
Writes Saved/Review/GrassSample/scene_actors.json: label, folder, class, mesh, world bounds and materials.
"""
import json
import os
import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
OUT = os.path.join(ROOT, "Saved", "Review", "GrassSample", "scene_actors.json")
MAP = "/Game/AITown/Maps/L_ToyTown_Residential_v3"

unreal.EditorLoadingAndSavingUtils.load_map(MAP)
eas = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
rows = []
for a in eas.get_all_level_actors():
    if not a:
        continue
    label = a.get_actor_label()
    folder = ""
    try:
        folder = str(a.get_folder_path())
    except Exception:
        pass
    row = {"label": label, "folder": folder, "class": a.get_class().get_name(),
           "loc": [round(float(v), 1) for v in (a.get_actor_location().x, a.get_actor_location().y, a.get_actor_location().z)]}
    try:
        origin, extent = a.get_actor_bounds(False)
        row["bounds"] = {"min": [round(float(origin.x - extent.x), 1), round(float(origin.y - extent.y), 1), round(float(origin.z - extent.z), 1)],
                         "max": [round(float(origin.x + extent.x), 1), round(float(origin.y + extent.y), 1), round(float(origin.z + extent.z), 1)]}
    except Exception as exc:
        row["boundsError"] = repr(exc)
    mesh_names = []
    try:
        for comp in a.get_components_by_class(unreal.StaticMeshComponent):
            sm = comp.get_editor_property("static_mesh")
            mesh_names.append(sm.get_path_name() if sm else None)
    except Exception as exc:
        row["meshError"] = repr(exc)
    row["meshes"] = mesh_names
    rows.append(row)
os.makedirs(os.path.dirname(OUT), exist_ok=True)
with open(OUT, "w", encoding="utf-8") as fp:
    json.dump({"map": MAP, "world": str(unreal.EditorLevelLibrary.get_editor_world().get_path_name()) if hasattr(unreal, "EditorLevelLibrary") else "", "actors": rows}, fp, indent=1)
unreal.log("[AITownGrassProbe] wrote %d actors to %s" % (len(rows), OUT))
