# -*- coding: utf-8 -*-
"""Independent validation of the exported AI Town / Fishing GLBs.

Run inside Blender (it re-imports every GLB into a fresh empty scene):
    blender.exe -b --factory-startup --python validate_fishing_assets.py

Checks:
  * GLB container validity, no external buffers, only mesh nodes, no images/textures/animations
  * per-primitive POSITION + NORMAL + indices, triangle count == audit
  * materials: exact names/order, alpha OPAQUE, no transparency extension, no double-sided shells
  * Blender re-import: names, material slots, smooth normals data, world bbox in metres == source audit
Writes qa/glb_validation.json and refreshes final .blend / GLB hashes in qa/mesh_audit.json.
"""
from __future__ import annotations

import sys
import os
import json
import struct
import hashlib
import math
from pathlib import Path

HERE = Path(__file__).resolve().parent
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))
import fishing_spec as spec

import bpy


def sha256_file(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def parse_glb(path):
    data = path.read_bytes()
    magic, ver, length = struct.unpack_from("<4sII", data, 0)
    out = {"magic": magic.decode("ascii", "replace"), "version": ver, "length_field": length, "bytes": len(data)}
    if magic != b"glTF" or ver != 2 or length != len(data):
        raise ValueError("bad GLB header")
    off = 12
    chunks = []
    while off < length:
        clen, ctype = struct.unpack_from("<II", data, off)
        off += 8
        chunks.append((ctype, data[off:off + clen]))
        off += clen
    out["chunks"] = [{"type_hex": hex(ct), "bytes": len(cb)} for ct, cb in chunks]
    j = json.loads(chunks[0][1].decode("utf-8"))
    out["binary_chunk_present"] = any(ct == 0x004E4942 for ct, _ in chunks)
    return out, j


def glb_report(path, expected_asset, audit):
    out, j = parse_glb(path)
    ex = audit["assets"][expected_asset]
    rep = {"file": path.name, "sha256": sha256_file(path), "bytes": out["bytes"], "glb_version": out["version"]}
    checks = {}
    checks["glb_header_and_single_bin_chunk"] = out["magic"] == "glTF" and out["version"] == 2 and out["binary_chunk_present"]
    checks["no_external_buffers"] = all("uri" not in b for b in j.get("buffers", []))
    checks["no_images_or_textures"] = not j.get("images") and not j.get("textures") and not j.get("samplers")
    checks["no_animations_skins_cameras"] = not j.get("animations") and not j.get("skins") and not j.get("cameras")
    checks["single_scene_single_node"] = len(j.get("scenes", [])) == 1 and len(j.get("nodes", [])) == 1 and "mesh" in j["nodes"][0]
    rep["generator"] = j.get("asset", {}).get("generator")
    rep["gltf_extensions_used"] = j.get("extensionsUsed", [])
    checks["no_lights_or_transmission_extensions"] = not any("transmission" in x.lower() or "lights" in x.lower() or "materials_volume" in x.lower() for x in rep["gltf_extensions_used"])
    node = j["nodes"][0]
    rep["node"] = {"name": node.get("name"), "translation": node.get("translation", [0, 0, 0]),
                   "rotation": node.get("rotation", [0, 0, 0, 1]), "scale": node.get("scale", [1, 1, 1])}
    checks["node_name_expected"] = node.get("name") == ex["object"]
    checks["node_identity_transform"] = ([round(x, 7) for x in rep["node"]["translation"]] == [0.0, 0.0, 0.0] and
                                         [round(x, 7) for x in rep["node"]["scale"]] == [1.0, 1.0, 1.0])
    mats = j.get("materials", [])
    rep["materials"] = []
    for m in mats:
        pbr = m.get("pbrMetallicRoughness", {})
        rep["materials"].append({
            "name": m.get("name"), "alphaMode": m.get("alphaMode", "OPAQUE"),
            "doubleSided": m.get("doubleSided", False), "baseColorFactor": pbr.get("baseColorFactor", [1, 1, 1, 1]),
            "metallicFactor": pbr.get("metallicFactor", 1.0), "roughnessFactor": pbr.get("roughnessFactor", 1.0),
            "emissiveFactor": m.get("emissiveFactor"), "extensions": m.get("extensions"),
        })
    names = [m["name"] for m in rep["materials"]]
    rep["material_names"] = names
    checks["material_names_and_order"] = names == ex["material_slots_in_order"]
    allowed_ext = {"KHR_materials_clearcoat"}
    checks["all_materials_opaque_alpha_1_no_transmission"] = all(
        m["alphaMode"] == "OPAQUE" and abs(m["baseColorFactor"][3] - 1.0) < 1e-6
        and set((m.get("extensions") or {}).keys()).issubset(allowed_ext)
        for m in rep["materials"])
    checks["no_transmission_or_other_unexpected_material_extensions"] = all(
        set((m.get("extensions") or {}).keys()).issubset(allowed_ext) for m in rep["materials"])
    rep["all_materials_double_sided"] = [m["doubleSided"] for m in rep["materials"]]
    checks["materials_single_sided"] = all(not m["doubleSided"] for m in rep["materials"])
    # primitives
    prims = []
    tri_total = 0
    for mesh in j.get("meshes", []):
        for p in mesh.get("primitives", []):
            attrs = p.get("attributes", {})
            idx = j["accessors"][p["indices"]] if "indices" in p else None
            pos = j["accessors"][attrs["POSITION"]]
            ntri = (idx["count"] // 3) if idx else (pos["count"] // 3)
            tri_total += ntri
            prims.append({"material": mats[p["material"]]["name"] if "material" in p else None,
                          "mode": p.get("mode", 4), "triangles": ntri, "position_count": pos["count"],
                          "has_normals": "NORMAL" in attrs, "attributes": sorted(attrs.keys()),
                          "indices_type": idx["componentType"] if idx else None})
    rep["primitives"] = prims
    rep["triangles_from_gltf"] = tri_total
    checks["one_primitive_per_material_slot"] = len(prims) == len(ex["material_slots_in_order"])
    checks["primitive_material_order_matches_slots"] = [p["material"] for p in prims] == ex["material_slots_in_order"]
    checks["triangles_match_audit"] = tri_total == ex["triangles"]
    checks["triangles_match_per_material"] = {p["material"]: p["triangles"] for p in prims} == ex["triangles_by_material"]
    checks["all_primitives_triangles_with_normals_no_uv"] = all(p["mode"] == 4 and p["has_normals"] and p["attributes"] == ["NORMAL", "POSITION"] for p in prims)
    checks["no_vertex_colors_or_texture_coords"] = all("COLOR_0" not in p["attributes"] and "TEXCOORD_0" not in p["attributes"] for p in prims)
    rep["checks_gltf"] = checks

    # ---- independent Blender re-import -------------------------------------
    bpy.ops.wm.read_factory_settings(use_empty=True)
    res = bpy.ops.import_scene.gltf(filepath=str(path))
    assert "FINISHED" in res
    mesh_objs = [o for o in bpy.context.scene.objects if o.type == "MESH"]
    imp = {"mesh_objects": [o.name for o in mesh_objs]}
    imp["import_ok"] = len(mesh_objs) == 1
    o = mesh_objs[0]
    bpy.context.view_layer.update()
    me = o.data
    me.calc_loop_triangles()
    imp["object_name"] = o.name
    imp["vertices"] = len(me.vertices)
    imp["triangles"] = len(me.loop_triangles)
    imp["polygons"] = len(me.polygons)
    imp["material_slots_in_order"] = [m.name if m else None for m in me.materials]
    imp["all_polygons_smooth"] = all(p.use_smooth for p in me.polygons)
    pts = [o.matrix_world @ v.co for v in me.vertices]
    mins = [min(p[i] for p in pts) for i in range(3)]
    maxs = [max(p[i] for p in pts) for i in range(3)]
    imp["bbox_blender_after_reimport_m"] = {"min": mins, "max": maxs, "size": [maxs[i] - mins[i] for i in range(3)]}
    # normals: glTF custom split normals survive; check via loop normals non-empty and unit-length
    try:
        me.calc_normals_split()
    except Exception:
        pass
    try:
        normals = [me.corner_normals[i].vector for i in range(len(me.loops))]
    except Exception:
        normals = [l.normal for l in me.loops]
    imp["loops_with_normals"] = sum(1 for n in normals if abs(n.length - 1.0) < 1e-3)
    imp["loops_total"] = len(me.loops)
    # glTF stores explicit normals, not Blender's per-face use_smooth flag. The importer may
    # flag polygons flat while still attaching valid custom split normals, so prove smoothness
    # geometrically: count corner normals that deliberately deviate from the faceted face normal.
    import math as _math
    deviating = 0
    shade_samples = []
    for p in me.polygons:
        fn = p.normal
        for li in p.loop_indices:
            n = normals[li]
            d = max(-1.0, min(1.0, fn.dot(n)))
            if _math.degrees(_math.acos(d)) > 1.0:
                deviating += 1
    imp["corner_normals_deviating_from_face_normal"] = deviating
    imp["corner_normals_deviated_fraction"] = round(deviating / max(1, len(me.loops)), 4)
    imp["importer_polygon_use_smooth_flag"] = all(p.use_smooth for p in me.polygons)
    eb = ex["bbox_blender_source_m"]
    tol = 2e-5
    smooth_ok = (imp["loops_with_normals"] == imp["loops_total"] and imp["loops_total"] > 0 and
                 ex["all_smooth_shaded"] and imp["corner_normals_deviating_from_face_normal"] > 0)
    imp["checks_import"] = {
        "object_name": o.name == ex["object"],
        "triangles": imp["triangles"] == ex["triangles"],
        "material_slots": imp["material_slots_in_order"] == ex["material_slots_in_order"],
        "smooth_normals_present": smooth_ok,
        "bbox_min_matches_source": all(abs(mins[i] - eb["min"][i]) < tol for i in range(3)),
        "bbox_max_matches_source": all(abs(maxs[i] - eb["max"][i]) < tol for i in range(3)),
        "bbox_size_matches_source": all(abs((maxs[i] - mins[i]) - eb["size"][i]) < tol for i in range(3)),
    }
    rep["blender_reimport"] = imp
    rep["pass"] = all(checks.values()) and all(imp["checks_import"].values())
    return rep


def main():
    spec.QA.mkdir(parents=True, exist_ok=True)
    audit_path = spec.QA / "mesh_audit.json"
    audit = json.loads(audit_path.read_text(encoding="utf-8"))
    report = {"validator": "validate_fishing_assets.py", "blender": bpy.app.version_string,
              "method": "pure GLB chunk/JSON parse + independent Blender glTF re-import into empty scene",
              "tolerance_m": 2e-5, "assets": {}}
    all_ok = True
    for key, info in spec.ASSETS.items():
        path = spec.OUT / info["glb"]
        r = glb_report(path, key, audit)
        report["assets"][key] = r
        all_ok = all_ok and r["pass"]
        print(f"[validate] {key}: pass={r['pass']} tris={r['triangles_from_gltf']} mats={len(r['materials'])} sha={r['sha256'][:12]}", flush=True)
    report["overall_pass"] = all_ok
    report["files"] = {}
    for p in [spec.BLEND_PATH] + [spec.OUT / info["glb"] for info in spec.ASSETS.values()]:
        report["files"][p.name] = {"bytes": p.stat().st_size, "sha256": sha256_file(p)}
    (spec.QA / "glb_validation.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")

    # refresh audit with the final staged blend hash (the raw build hash is kept for provenance)
    raw = audit.get("blend_sha256_raw_save") or audit.get("blend_sha256")
    audit["blend_sha256_raw_save"] = raw
    audit["blend_sha256"] = sha256_file(spec.BLEND_PATH)
    audit["blend_staged_presentation"] = True
    audit["staged_main_scene_description"] = "Opening FishingAssets.blend shows the posed hero line-up in Cycles stage; local mesh data and exported GLBs remain at documented origins."
    for key, r in report["assets"].items():
        audit["assets"][key]["glb_sha256"] = r["sha256"]
        audit["assets"][key]["glb_bytes"] = r["bytes"]
    audit_path.write_text(json.dumps(audit, ensure_ascii=False, indent=2), encoding="utf-8")
    print("FISHING_VALIDATE_OK" if all_ok else "FISHING_VALIDATE_FAILED", flush=True)
    if not all_ok:
        raise SystemExit(1)


if __name__ == "__main__":
    main()
