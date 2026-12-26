# -*- coding: utf-8 -*-
"""P12: import the project-original Grass raw GLBs into Content as static meshes (read-only on raw).

Run (UnrealEditor closed):
  UnrealEditor-Cmd.exe D:\\ai_game\\AITown.uproject -run=pythonscript ^
      -script="D:\\ai_game\\Tools\\Unreal\\import_grass_art.py" -unattended -nosplash

Raw (never written):   Art/Created/Production/Grass/SM_*.glb      (Blender metres, GLB Y-up)
Output:                /Game/AITown/Art/Created/Grass/SM_*/StaticMeshes/SM_*   (static meshes, cm, Z-up)
                       (Interchange also emits its own placeholder material / texture assets under each SM_* folder)
Report:                Saved/Review/GrassSample/import_grass_art_report.json

The mesh is authored with UV0 = (root->tip 0..1, wind weight 0..1) and COLOR_0 = (height, wind weight, per-element random, 1).
Runtime grass materials (Tools/Unreal/build_grass_materials.py) use UV0 as the primary height/wind-weight source, so a
dropped COLOR_0 could never break wind; COLOR_0.B is an optional per-element phase/colour variation input (audited in-game).
Nanite is disabled: these are 110-300 triangle ribbon tufts instanced through HISM, the same reason P10 props disable it.
"""
import json
import os
import struct
import traceback

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
RAW_DIR = os.path.join(ROOT, "Art", "Created", "Production", "Grass")
DEST_ROOT = "/Game/AITown/Art/Created/Grass"
REVIEW_DIR = os.path.join(ROOT, "Saved", "Review", "GrassSample")
REPORT_PATH = os.path.join(REVIEW_DIR, "import_grass_art_report.json")
REPORT = {"rawDir": RAW_DIR, "destRoot": DEST_ROOT, "meshes": [], "errors": [], "rawFiles": [], "missing": []}

EXPECTED = [
    "SM_Grass_Short_A", "SM_Grass_Short_B", "SM_Grass_Short_C", "SM_Grass_Lush_A", "SM_Grass_Lush_B",
    "SM_Grass_Dry_A", "SM_Grass_Dry_B", "SM_Flower_White_A", "SM_Flower_Pink_A", "SM_Flower_Yellow_A",
    "SM_Reed_A", "SM_Reed_B",
]


def log(msg):
    unreal.log("[AITownGrassImport] " + str(msg))


def read_glb_summary(path):
    """Decode the raw GLB JSON just enough to report authoring-side attributes (no geometry is rewritten)."""
    out = {"raw": os.path.basename(path), "bytes": os.path.getsize(path)}
    with open(path, "rb") as fp:
        data = fp.read()
    magic, version, total = struct.unpack_from("<4sII", data, 0)
    if magic != b"glTF":
        raise RuntimeError("not a GLB: " + path)
    clen, ctype = struct.unpack_from("<II", data, 12)
    gltf = json.loads(data[20:20 + clen])
    out["doubleSided"] = [bool(m.get("doubleSided")) for m in gltf.get("materials", [])]
    out["materials"] = [m.get("name") for m in gltf.get("materials", [])]
    out["accessorCount"] = len(gltf.get("accessors", []))
    prims = []
    for mesh in gltf.get("meshes", []):
        for prim in mesh.get("primitives", []):
            attrs = prim.get("attributes", {})
            acc = gltf.get("accessors", [])
            pos = acc[attrs["POSITION"]] if "POSITION" in attrs else None
            uv = acc[attrs["TEXCOORD_0"]] if "TEXCOORD_0" in attrs else None
            col = acc[attrs["COLOR_0"]] if "COLOR_0" in attrs else None
            idx = acc[prim["indices"]] if "indices" in prim else None
            prims.append({
                "material": gltf["materials"][prim["material"]]["name"] if "material" in prim else None,
                "vertices": pos.get("count") if pos else None,
                "triangles": (idx.get("count", 0) // 3) if idx else None,
                "attributes": sorted(attrs.keys()),
                "positionMin": pos.get("min") if pos else None,
                "positionMax": pos.get("max") if pos else None,
                "uv0Present": uv is not None,
                "color0Present": col is not None,
                "color0ComponentType": col.get("componentType") if col else None,
            })
    out["primitives"] = prims
    out["nodes"] = [n.get("name") for n in gltf.get("nodes", [])]
    return out


def import_glb(source_file, dest_path, dest_name):
    task = unreal.AssetImportTask()
    task.filename = source_file
    task.destination_path = dest_path
    task.destination_name = dest_name
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.replace_existing_settings = False
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return [str(p) for p in task.get_editor_property("imported_object_paths")]


def disable_nanite(library, mesh):
    settings = mesh.get_editor_property("nanite_settings")
    if not settings.enabled:
        return False
    settings.enabled = False
    try:
        subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        subsystem.set_nanite_settings(mesh, settings, True)
    except Exception:  # noqa: BLE001
        pass
    mesh.set_editor_property("nanite_settings", settings)
    library.save_loaded_asset(mesh, False)
    return True


def describe_static(library, mesh, asset_path):
    bb = mesh.get_bounding_box()
    entry = {
        "asset": asset_path,
        "boundsMin": [round(float(bb.min.x), 3), round(float(bb.min.y), 3), round(float(bb.min.z), 3)],
        "boundsMax": [round(float(bb.max.x), 3), round(float(bb.max.y), 3), round(float(bb.max.z), 3)],
    }
    try:
        entry["materialSlots"] = [mesh.get_material(i).get_path_name() if mesh.get_material(i) else None for i in range(mesh.get_num_sections(0))]
    except Exception as exc:  # noqa: BLE001
        entry["materialSlotsError"] = repr(exc)
    for label, fn in (
        ("numLODs", lambda: mesh.get_num_lods()),
        ("numTrianglesLOD0", lambda: mesh.get_num_triangles(0)),
    ):
        try:
            entry[label] = int(fn())
        except Exception as exc:  # noqa: BLE001
            entry[label + "Error"] = repr(exc)
    entry["naniteEnabled"] = bool(mesh.get_editor_property("nanite_settings").enabled)
    return entry


def main():
    log("ROOT=" + ROOT)
    os.makedirs(REVIEW_DIR, exist_ok=True)
    library = unreal.EditorAssetLibrary
    if not os.path.isdir(RAW_DIR):
        raise RuntimeError("raw Grass directory missing: " + RAW_DIR)
    present = sorted(f[:-4] for f in os.listdir(RAW_DIR) if f.lower().endswith(".glb") and f.startswith("SM_"))
    REPORT["rawFiles"] = present
    REPORT["missing"] = [n for n in EXPECTED if n not in present]
    for name in present:
        source_file = os.path.join(RAW_DIR, name + ".glb")
        try:
            raw = read_glb_summary(source_file)
            imported = import_glb(source_file, DEST_ROOT, name)
            meshes = []
            for path in imported:
                obj = unreal.load_asset(path)
                if isinstance(obj, unreal.StaticMesh):
                    meshes.append((path, obj))
            if not meshes:
                # Interchange sometimes reports only children; scan the folder for the static mesh.
                for path in library.list_assets(DEST_ROOT + "/" + name, recursive=True, include_folder=False):
                    obj = unreal.load_asset(str(path).split(".")[0])
                    if isinstance(obj, unreal.StaticMesh):
                        meshes.append((str(path).split(".")[0], obj))
            entry = {"name": name, "rawSummary": raw, "importedObjectPaths": imported, "staticMeshes": []}
            for path, mesh in meshes:
                disabled = disable_nanite(library, mesh)
                desc = describe_static(library, mesh, path)
                desc["naniteDisabledByImport"] = bool(disabled)
                entry["staticMeshes"].append(desc)
                log("MESH %s -> %s bounds=%s..%s tris=%s slots=%s" % (
                    name, path, desc["boundsMin"], desc["boundsMax"], desc.get("numTrianglesLOD0"), desc.get("materialSlots")))
            if not entry["staticMeshes"]:
                raise RuntimeError("no StaticMesh was imported for " + name + "; imported=" + repr(imported))
            REPORT["meshes"].append(entry)
        except Exception:  # noqa: BLE001
            err = traceback.format_exc()
            REPORT["errors"].append({"name": name, "error": err})
            log("ERROR " + name + "\n" + err)
    # Snapshot provenance of artist's manifest / QA if already delivered (copy only; raw untouched).
    for fname in ("manifest.md", "Grass_QA.json"):
        s = os.path.join(RAW_DIR, fname)
        if os.path.isfile(s):
            with open(s, "rb") as src:
                data = src.read()
            with open(os.path.join(REVIEW_DIR, "upstream_" + fname), "wb") as dst:
                dst.write(data)
            REPORT.setdefault("upstreamFiles", []).append({"file": fname, "bytes": len(data)})
    REPORT["assetTree"] = sorted(str(p) for p in library.list_assets(DEST_ROOT, recursive=True, include_folder=False))
    with open(REPORT_PATH, "w", encoding="utf-8") as fp:
        json.dump(REPORT, fp, indent=1, ensure_ascii=False)
    log("DONE meshes=%d errors=%d missing=%s report=%s" % (len(REPORT["meshes"]), len(REPORT["errors"]), REPORT["missing"], REPORT_PATH))


main()
