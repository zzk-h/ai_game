# -*- coding: utf-8 -*-
"""Import the project-original "Created" production art (raw GLB assets) into Content with UE's own importers.

Run (UnrealEditor closed):
  UnrealEditor-Cmd.exe D:\\ai_game\\AITown.uproject -run=pythonscript ^
      -script="D:\\ai_game\\Tools\\Unreal\\import_created_art.py" -unattended -nosplash

Only reads the raw deliverables under Art/Created/Production/ (never writes there).
Outputs:  Content/AITown/Art/Created/Rice/*          four static meshes (unripe/mature, paddy/clump)
          Content/AITown/Art/Created/Fishing/*       fish x2, rod core/full, bobber
          Content/AITown/Art/Created/WorkAnim/GLB_*  GLB fallback import: Planting_Anim / Fishing_Anim on their
                                                     glTF skeleton (correct Z-up/cm bone space, see notes below)
          Saved/Review/import_created_art_report.json

Why the work animations come from raw/Planting.glb + raw/Fishing.glb instead of raw/*.fbx:
  The FBX files contain the animation in Y-up / metre authoring space (root rotation -90deg about X, hips
  translation about -0.345 instead of +34.5 cm). Imported "as is" onto the existing glTF-imported
  TownFarmer_Skeleton they do not share the skeleton's local bone frames/units, and UE's Python API exposes
  neither AnimSequence.SetSkeleton/ReplaceSkeleton nor a bone-track writer to repair that afterwards.
  (Both Interchange and legacy FbxFactory were tried in Saved/Review/probe_legacy_fbx_import.log - identical
  raw-space data.) The delivered skinned GLB fallbacks contain the same 3.000 s animations and ARE converted
  by UE's glTF importer into the UE skeleton convention: root identity, hips T=(-2.49,1.54,31.60) cm at
  frame 22 - the same local frames the stock TownFarmer/TownTraveler animations use. The game plays these
  AnimSequences on the existing single-mesh character (TownPlayerPawn); only anim sequences are used.
"""
import json
import os
import traceback

import unreal

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
DEST_ROOT = "/Game/AITown/Art/Created"
WORK_DEST = DEST_ROOT + "/WorkAnim"
REPORT_PATH = os.path.join(ROOT, "Saved", "Review", "import_created_art_report.json")
REPORT = {"staticMeshes": [], "animations": [], "assets": {}, "errors": [], "cleanup": []}
STATIC_FOLDERS = (DEST_ROOT + "/Rice", DEST_ROOT + "/Fishing")
STOCK_SKELETONS = (
    "/Game/AITown/Art/KayKit/Adventurers/TownFarmer/SkeletalMeshes/TownFarmer_Skeleton",
    "/Game/AITown/Art/KayKit/Adventurers/TownTraveler/SkeletalMeshes/TownTraveler_Skeleton",
)
IMPORTED_SKELETONS = (
    WORK_DEST + "/GLB_Planting/Planting/SkeletalMeshes/root_Skeleton",
    WORK_DEST + "/GLB_Fishing/Fishing/SkeletalMeshes/root_Skeleton",
)


def log(msg):
    unreal.log("[AITownImport] " + str(msg))


def raw_path(*parts):
    return os.path.join(ROOT, "Art", "Created", "Production", *parts)


def import_file(source_file, dest_path, dest_name, options=None, factory=None):
    task = unreal.AssetImportTask()
    task.filename = source_file
    task.destination_path = dest_path
    task.destination_name = dest_name
    task.automated = True
    task.replace_existing = True
    task.save = True
    task.replace_existing_settings = False
    if options is not None:
        task.options = options
    if factory is not None:
        task.factory = factory
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    imported = [str(p) for p in task.get_editor_property("imported_object_paths")]
    return imported


def measure_static(asset_path):
    mesh = unreal.load_asset(asset_path)
    if not isinstance(mesh, unreal.StaticMesh):
        return None
    bb = mesh.get_bounding_box()
    mats = []
    try:
        for i in range(mesh.get_num_sections(0)):
            m = mesh.get_material(i)
            mats.append(m.get_path_name() if m else None)
    except Exception as exc:  # noqa: BLE001 - diagnostic only
        mats.append("material probe failed: %r" % (exc,))
    return {
        "path": asset_path,
        "boundsMin": [round(float(bb.min.x), 3), round(float(bb.min.y), 3), round(float(bb.min.z), 3)],
        "boundsMax": [round(float(bb.max.x), 3), round(float(bb.max.y), 3), round(float(bb.max.z), 3)],
        "materials": mats,
    }


def disable_nanite(library, asset_path, mesh):
    """glTF Interchange enables Nanite on imported static meshes, but its generated constant-colour material
    instances do not carry the Nanite usage flag -> the game would draw them with the Default Material.
    These props are a few thousand triangles each, so plain (non-Nanite) static meshes are the right fit."""
    settings = mesh.get_editor_property("nanite_settings")
    if not settings.enabled:
        return False
    settings.enabled = False
    try:
        subsystem = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        subsystem.set_nanite_settings(mesh, settings, True)
    except Exception:  # noqa: BLE001 - fall back to plain property write below
        mesh.set_editor_property("nanite_settings", settings)
    mesh.set_editor_property("nanite_settings", settings)
    library.save_loaded_asset(mesh, False)
    return True


def add_work_skeleton_compatibility(library):
    """The GLB-imported work animations live on their own glTF-imported copy of the Rogue rig. Mark each copy
    as a compatible source skeleton on the stock player skeletons (additive list only; bone data untouched)
    so UE's FScoredSkeletonRemapping maps the tracks onto TownFarmer / TownTraveler by bone name."""
    result = []
    imported = []
    for path in IMPORTED_SKELETONS:
        sk = unreal.load_asset(path)
        result.append({"imported": path, "loaded": bool(sk)})
        if sk:
            imported.append(sk)
    if not imported:
        return result
    for path in STOCK_SKELETONS:
        target = unreal.load_asset(path)
        if not target:
            result.append({"target": path, "loaded": False})
            continue
        before = [str(s.get_path_name()) if s else None for s in target.get_editor_property("compatible_skeletons")]
        added = []
        for sk in imported:
            try:
                if sk != target:
                    target.add_compatible_skeleton(sk)
                    added.append(sk.get_path_name())
            except Exception as exc:  # noqa: BLE001
                result.append({"target": path, "addError": repr(exc)})
        after = [str(s.get_path_name()) if s else None for s in target.get_editor_property("compatible_skeletons")]
        if after != before:
            library.save_loaded_asset(target, False)
        result.append({"target": path, "before": before, "after": after, "added": added})
    return result


def main():
    log("ROOT=" + ROOT)
    library = unreal.EditorAssetLibrary

    # Clean up probe assets created while evaluating importers (safe if absent).
    for stale in ("/Game/AITown/Art/Created/_ImportProbe",
                  WORK_DEST + "/AS_TownFarmer_Planting", WORK_DEST + "/AS_TownFarmer_Fishing"):
        try:
            if library.does_directory_exist(stale):
                ok = library.delete_directory(stale)
                REPORT["cleanup"].append({"deletedDirectory": stale, "ok": bool(ok)})
            elif library.does_asset_exist(stale):
                ok = library.delete_asset(stale)
                REPORT["cleanup"].append({"deletedAsset": stale, "ok": bool(ok)})
        except Exception as exc:  # noqa: BLE001
            REPORT["cleanup"].append({"path": stale, "error": repr(exc)})

    statics = [
        (raw_path("Rice", "SM_Rice_Unripe_Paddy.glb"), DEST_ROOT + "/Rice", "SM_Rice_Unripe_Paddy"),
        (raw_path("Rice", "SM_Rice_Mature_Paddy.glb"), DEST_ROOT + "/Rice", "SM_Rice_Mature_Paddy"),
        (raw_path("Rice", "SM_Rice_Unripe_Clump.glb"), DEST_ROOT + "/Rice", "SM_Rice_Unripe_Clump"),
        (raw_path("Rice", "SM_Rice_Mature_Clump.glb"), DEST_ROOT + "/Rice", "SM_Rice_Mature_Clump"),
        (raw_path("Fishing", "Fish_Normal_Unripe.glb"), DEST_ROOT + "/Fishing", "SM_Fish_Normal_Unripe"),
        (raw_path("Fishing", "Fish_Normal_Ripe.glb"), DEST_ROOT + "/Fishing", "SM_Fish_Normal_Ripe"),
        (raw_path("Fishing", "Prop_FishingRod_Core.glb"), DEST_ROOT + "/Fishing", "SM_Prop_FishingRod_Core"),
        (raw_path("Fishing", "Prop_FishingRod.glb"), DEST_ROOT + "/Fishing", "SM_Prop_FishingRod"),
        (raw_path("Fishing", "Prop_Bobber.glb"), DEST_ROOT + "/Fishing", "SM_Prop_Bobber"),
    ]
    for source_file, dest_path, dest_name in statics:
        try:
            if not os.path.isfile(source_file):
                raise RuntimeError("missing raw file " + source_file)
            imported = import_file(source_file, dest_path, dest_name)
            REPORT["staticMeshes"].append({"raw": os.path.basename(source_file), "importedObjectPaths": imported})
            log("STATIC %s -> %d objects (%s)" % (os.path.basename(source_file), len(imported), imported[-1] if imported else "none"))
        except Exception:  # noqa: BLE001
            err = traceback.format_exc()
            REPORT["errors"].append(err)
            log("ERROR static " + source_file + "\n" + err)

    # Work animations: use the delivered skinned GLB fallback (same source actions, UE-converted bone space).
    for tag in ("Planting", "Fishing"):
        try:
            source_file = raw_path("Animations", "raw", tag + ".glb")
            imported = import_file(source_file, WORK_DEST + "/GLB_" + tag, "")
            REPORT["animations"].append({"raw": os.path.basename(source_file), "importedObjectPaths": imported})
            log("ANIM-GLB %s -> %d objects" % (os.path.basename(source_file), len(imported)))
        except Exception:  # noqa: BLE001
            err = traceback.format_exc()
            REPORT["errors"].append(err)
            log("ERROR anim " + tag + "\n" + err)

    # Post-process the imported props: plain (non-Nanite) static meshes so the Interchange constant-colour
    # materials are actually used in game, instead of the "missing usage flag Nanite -> Default Material" path.
    for folder in STATIC_FOLDERS:
        for asset_path in sorted(str(p) for p in library.list_assets(folder, recursive=True, include_folder=False)):
            asset = unreal.load_asset(asset_path)
            if isinstance(asset, unreal.StaticMesh):
                try:
                    changed = disable_nanite(library, asset_path, asset)
                    REPORT.setdefault("naniteDisabled", []).append({"path": asset_path, "changed": bool(changed)})
                    log("NANITE-OFF %s changed=%s" % (asset_path, changed))
                except Exception:  # noqa: BLE001
                    err = traceback.format_exc()
                    REPORT["errors"].append(err)
                    log("ERROR nanite-off " + asset_path + "\n" + err)

    # Let UE remap the GLB work animation tracks by bone name onto the stock player skeletons.
    try:
        REPORT["skeletonCompatibility"] = add_work_skeleton_compatibility(library)
        log("SKELETON-COMPAT " + json.dumps(REPORT["skeletonCompatibility"]))
    except Exception:  # noqa: BLE001
        err = traceback.format_exc()
        REPORT["errors"].append(err)
        log("ERROR skeleton compatibility\n" + err)

    # Enumerate the final deliverable folders + report measured bounds / animation provenance.
    lib = unreal.AnimationLibrary
    for folder in (DEST_ROOT + "/Rice", DEST_ROOT + "/Fishing", WORK_DEST):
        paths = sorted(str(p) for p in library.list_assets(folder, recursive=True, include_folder=False))
        REPORT["assets"][folder] = paths
        log("ASSETS %s (%d)" % (folder, len(paths)))
        for p in paths:
            asset = unreal.load_asset(p)
            if isinstance(asset, unreal.StaticMesh):
                entry = measure_static(p)
                REPORT.setdefault("measuredMeshes", []).append(entry)
                log("MESH %s min=%s max=%s sections=%d" % (p, entry["boundsMin"], entry["boundsMax"], len(entry["materials"])))
            elif isinstance(asset, unreal.AnimSequence):
                entry = {"path": p, "lengthSeconds": round(float(lib.get_sequence_length(asset)), 4), "numFrames": int(lib.get_num_frames(asset))}
                try:
                    entry["skeleton"] = asset.get_editor_property("skeleton").get_path_name()
                except Exception as exc:  # noqa: BLE001
                    entry["skeleton"] = "n/a %r" % (exc,)
                try:
                    for bone in ("root", "hips", "hand_r"):
                        pose = lib.get_bone_pose_for_frame(asset, bone, 22, False)
                        t, r = pose.translation, pose.rotation
                        entry[bone + "@22"] = "T=(%.4f,%.4f,%.4f) R=(%.4f,%.4f,%.4f,%.4f)" % (t.x, t.y, t.z, r.x, r.y, r.z, r.w)
                except Exception as exc:  # noqa: BLE001
                    entry["poseProbe"] = "n/a %r" % (exc,)
                REPORT.setdefault("measuredAnimations", []).append(entry)
                log("ANIM " + json.dumps(entry))
            elif isinstance(asset, unreal.Skeleton):
                try:
                    entry = {"path": p, "compatible": [str(s.get_path_name()) for s in asset.get_editor_property("compatible_skeletons")]}
                except Exception as exc:  # noqa: BLE001
                    entry = {"path": p, "compatible": "n/a %r" % (exc,)}
                REPORT.setdefault("measuredSkeletons", []).append(entry)
                log("SKELETON " + json.dumps(entry))

    # Calibration reference for the lake surface (existing water tiles; nothing is modified here).
    try:
        water = unreal.load_asset("/Game/AITown/Art/KayKit/Hex/Tiles/hex_water/StaticMeshes/hex_water")
        if water:
            bb = water.get_bounding_box()
            REPORT["hexWaterBounds"] = {"min": [bb.min.x, bb.min.y, bb.min.z], "max": [bb.max.x, bb.max.y, bb.max.z]}
            log("HEX_WATER bounds " + json.dumps(REPORT["hexWaterBounds"]))
    except Exception as exc:  # noqa: BLE001
        log("hex_water probe failed %r" % (exc,))

    os.makedirs(os.path.dirname(REPORT_PATH), exist_ok=True)
    with open(REPORT_PATH, "w", encoding="utf-8") as handle:
        json.dump(REPORT, handle, indent=2)
    log("DONE errors=%d report=%s" % (len(REPORT["errors"]), REPORT_PATH))


main()
