# -*- coding: utf-8 -*-
"""Import the game-ready tile-rework GLBs (merged meshes with COLOR_0 vertex colours) into new Content assets and
author a tiny shared vertex-colour material. Does NOT touch raw KayKit or the v3 map; writes only new assets under
/Game/AITown/Art/Created/Tiles/Rework and a JSON report under Saved/Review/TileRework/UE_Slice/.
Run: UnrealEditor-Cmd.exe D:\\ai_game\\AITown.uproject -run=pythonscript -script="Tools\\Unreal\\import_tile_rework_assets.py" -unattended -nosplash
"""
import os, json, traceback
import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
SRC = os.path.join(ROOT, "Saved", "Review", "TileRework", "UE_Slice", "GameReadyGLB")
DEST = "/Game/AITown/Art/Created/Tiles/Rework"
REPORT_PATH = os.path.join(ROOT, "Saved", "Review", "TileRework", "UE_Slice", "ue_import_report.json")
MEL = unreal.MaterialEditingLibrary
EAL = unreal.EditorAssetLibrary
REPORT = {"dest": DEST, "meshes": [], "materials": [], "errors": []}
ASSETS = ["SM_TileRework_Grass", "SM_TileRework_RoadA", "SM_TileRework_RoadB", "SM_TileRework_RoadE", "SM_TileRework_RoadF", "SM_TileRework_RoadH", "SM_TileRework_RoadM", "SM_TileRework_RoadK", "SM_TileRework_Water"]


def log(msg): unreal.log("[AITownTileReworkImport] " + str(msg))


def import_glb(name):
    task = unreal.AssetImportTask()
    task.filename = os.path.join(SRC, name + ".glb")
    task.destination_path = DEST
    task.destination_name = name
    task.automated = True; task.replace_existing = True; task.save = True; task.replace_existing_settings = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    paths = [str(p) for p in task.get_editor_property("imported_object_paths")]
    sm = None
    for p in paths:
        obj = unreal.load_asset(p.split(".")[0])
        if isinstance(obj, unreal.StaticMesh): sm = obj
    if sm is None:
        obj = unreal.load_asset(DEST + "/" + name + "/StaticMeshes/" + name)
        if isinstance(obj, unreal.StaticMesh): sm = obj
    return paths, sm


def make_vertex_material(name, roughness, specular, parent=None):
    full = DEST + "/" + name
    if EAL.does_asset_exist(full):
        try: EAL.delete_asset(full)
        except Exception as exc: log("delete material %s: %r" % (name, exc))
    mat = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, DEST, unreal.Material, unreal.MaterialFactoryNew())
    if parent is not None:
        pass
    vc = MEL.create_material_expression(mat, unreal.MaterialExpressionVertexColor, -420, 0)
    # vertex colour RGB -> base colour
    con = False
    for out_name in ("RGB", "", "RGBA"):
        try:
            if MEL.connect_material_property(vc, out_name, unreal.MaterialProperty.MP_BASE_COLOR):
                con = True; log("%s vertexcolor output '%s' -> BaseColor" % (name, out_name)); break
        except Exception as exc:
            log("connect try %r: %r" % (out_name, exc))
    if not con:
        raise RuntimeError("vertex colour connection failed for " + name)
    # roughness scalar parameter
    rnode = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -420, 220)
    rnode.set_editor_property("parameter_name", "Roughness"); rnode.set_editor_property("default_value", float(roughness))
    MEL.connect_material_property(rnode, "", unreal.MaterialProperty.MP_ROUGHNESS)
    snode = MEL.create_material_expression(mat, unreal.MaterialExpressionScalarParameter, -420, 330)
    snode.set_editor_property("parameter_name", "Specular"); snode.set_editor_property("default_value", float(specular))
    try: MEL.connect_material_property(snode, "", unreal.MaterialProperty.MP_SPECULAR)
    except Exception as exc: log("specular connect: %r" % exc)
    MEL.recompile_material(mat)
    EAL.save_asset(full)
    REPORT["materials"].append({"name": name, "path": full, "roughness": roughness, "specular": specular})
    return mat


try:
    EAL.make_directory(DEST)
    matte = make_vertex_material("M_TileRework_MatteVertexColor", 0.58, 0.32)
    watermat = make_vertex_material("M_TileRework_WaterVertexColor", 0.24, 0.50)
    for name in ASSETS:
        try:
            paths, sm = import_glb(name)
            entry = {"asset": name, "importedObjectPaths": paths, "ok": sm is not None}
            if sm is not None:
                mat = watermat if name.endswith("Water") else matte
                try:
                    sm.set_material(0, mat)
                except Exception as exc:
                    log("set_material direct failed: %r" % exc)
                    try: unreal.StaticMeshEditorSubsystem.set_material(sm, mat, 0)
                    except Exception as exc2: log("subsystem set_material failed: %r" % exc2)
                EAL.save_loaded_asset(sm)
                bb = sm.get_bounding_box()
                mats = []
                try:
                    for i in range(sm.get_num_sections(0)):
                        m = sm.get_material(i); mats.append(m.get_path_name() if m else None)
                except Exception as exc: mats.append("probe:%r" % exc)
                entry.update({"packagePath": sm.get_path_name(), "boundsMin": [round(float(bb.min.x), 2), round(float(bb.min.y), 2), round(float(bb.min.z), 2)], "boundsMax": [round(float(bb.max.x), 2), round(float(bb.max.y), 2), round(float(bb.max.z), 2)], "materials": mats})
                try: entry["triangles"] = int(sm.get_num_triangles(0))
                except Exception as exc: entry["trianglesError"] = repr(exc)
            REPORT["meshes"].append(entry); log("imported " + name + " :: " + str(entry))
        except Exception:
            REPORT["errors"].append({"asset": name, "traceback": traceback.format_exc()})
except Exception:
    REPORT["errors"].append({"asset": "global", "traceback": traceback.format_exc()})
with open(REPORT_PATH, "w", encoding="utf-8") as f: json.dump(REPORT, f, indent=1, ensure_ascii=False)
log("REPORT " + REPORT_PATH + " errors=" + str(len(REPORT["errors"])))
unreal.SystemLibrary.quit_editor()
