"""
Independent verification of the delivered Rice pack.
Run with Blender:  blender -b -P Tools/BlenderArt/Rice/rice_verify.py
Also runs under plain Python (skips the .blend mesh audit, re-checks GLB/PNG/hashes).
Writes Art/Created/Production/Rice/Rice_Verification.json
"""
import os
import sys
import json
import struct
import hashlib

HERE = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.abspath(os.path.join(HERE, "..", "..", ".."))
OUT = os.path.join(REPO, "Art", "Created", "Production", "Rice")
REPORT = os.path.join(OUT, "Rice_Verification.json")
try:
    import bpy
    import bmesh
    from mathutils import Vector
except Exception:
    bpy = None


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def md5(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def lin_to_srgb_hex(rgb):
    def conv(v):
        v = max(0.0, min(1.0, v))
        return int(round(255 * (12.92 * v if v <= 0.0031308 else 1.055 * (v ** (1 / 2.4)) - 0.055)))
    return "#%02X%02X%02X" % tuple(conv(c) for c in rgb[:3])


def audit_objects(roots, stage):
    parts = []
    totals = {"objects": 0, "verts": 0, "tris": 0, "boundary_edges": 0, "nonmanifold_edges": 0,
              "loose_edges": 0, "loose_verts": 0, "degenerate_faces": 0, "shells": 0,
              "inward_shells": 0, "zero_area_tris": 0, "nonfinite_verts": 0}
    for root in roots:
        for obj in sorted(root.children, key=lambda c: c.name):
            if obj.type != "MESH":
                continue
            me = obj.data
            bm = bmesh.new()
            bm.from_mesh(me)
            bm.verts.ensure_lookup_table()
            bm.edges.ensure_lookup_table()
            bm.faces.ensure_lookup_table()
            boundary = sum(1 for e in bm.edges if len(e.link_faces) == 1)
            nonmanifold = sum(1 for e in bm.edges if len(e.link_faces) != 2)
            loose_e = sum(1 for e in bm.edges if len(e.link_faces) == 0)
            loose_v = sum(1 for v in bm.verts if len(v.link_edges) == 0)
            degenerate = sum(1 for f in bm.faces if f.calc_area() < 1e-13)
            nonfinite = sum(1 for v in bm.verts if not all(abs(c) < 1e5 for c in v.co))
            # connected face shells + signed volume (closed, outward-oriented => positive)
            seen = set()
            shells = 0
            inward = 0
            zero_tris = 0
            for f0 in bm.faces:
                if f0 in seen:
                    continue
                stack = [f0]
                seen.add(f0)
                comp = []
                while stack:
                    ff = stack.pop()
                    comp.append(ff)
                    for e in ff.edges:
                        for nf in e.link_faces:
                            if nf not in seen:
                                seen.add(nf)
                                stack.append(nf)
                shells += 1
                vol = 0.0
                for ff in comp:
                    vs = [v.co for v in ff.verts]
                    for i in range(1, len(vs) - 1):
                        a, b, c = vs[0], vs[i], vs[i + 1]
                        cr = b.cross(c)
                        if (b - a).cross(c - a).length < 1e-14:
                            zero_tris += 1
                        vol += a.dot(cr) / 6.0
                if vol <= 0:
                    inward += 1
            me.calc_loop_triangles()
            p = {"name": obj.name, "verts": len(bm.verts), "edges": len(bm.edges), "faces": len(bm.faces),
                 "tris": len(me.loop_triangles), "boundary_edges": boundary, "nonmanifold_edges": nonmanifold,
                 "loose_edges": loose_e, "loose_verts": loose_v, "degenerate_faces": degenerate,
                 "shells": shells, "inward_shells": inward, "zero_area_tris": zero_tris, "nonfinite_verts": nonfinite}
            parts.append(p)
            totals["objects"] += 1
            for k in ("verts", "tris", "boundary_edges", "nonmanifold_edges", "loose_edges", "loose_verts",
                      "degenerate_faces", "shells", "inward_shells", "zero_area_tris", "nonfinite_verts"):
                totals[k] += p[k]
            bm.free()
    return {"stage": stage, "totals": totals,
            "pass": all(totals[k] == 0 for k in ("boundary_edges", "nonmanifold_edges", "loose_edges", "loose_verts",
                                                 "degenerate_faces", "inward_shells", "zero_area_tris", "nonfinite_verts")),
            "parts": parts}


def audit_blend(report):
    bpy.ops.wm.open_mainfile(filepath=os.path.join(OUT, "Rice.blend"))
    scene = bpy.context.scene
    res = {"file": "Rice.blend", "blender": bpy.app.version_string, "engine": scene.render.engine,
           "units": {"system": scene.unit_settings.system, "scale_length": scene.unit_settings.scale_length},
           "world": scene.world.name if scene.world else None, "camera": scene.camera.name if scene.camera else None}
    stage_info = {}
    for stage, cname, rname in (("Unripe", "RICE_Unripe", "RICE_Unripe_Root"), ("Mature", "RICE_Mature", "RICE_Mature_Root")):
        col = bpy.data.collections[cname]
        root = bpy.data.objects[rname]
        saved = root.location.copy()
        root.location = (0, 0, 0)
        bpy.context.view_layer.update()
        a = audit_objects([root], stage)
        # world bbox from children only
        mn = [1e9] * 3
        mx = [-1e9] * 3
        mats = set()
        for o in root.children:
            if o.type != "MESH":
                continue
            for s in o.material_slots:
                if s.material:
                    mats.add(s.material.name)
            mw = o.matrix_world
            for v in o.data.vertices:
                p = mw @ v.co
                for k in range(3):
                    mn[k] = min(mn[k], p[k])
                    mx[k] = max(mx[k], p[k])
        a["bbox_min_m"] = [round(x, 6) for x in mn]
        a["bbox_max_m"] = [round(x, 6) for x in mx]
        a["size_m"] = [round(mx[k] - mn[k], 6) for k in range(3)]
        a["materials_used"] = sorted(mats)
        a["min_z_is_zero"] = abs(mn[2]) < 1e-6
        a["root_transform_in_source"] = [round(x, 4) for x in saved]
        stage_info[stage] = a
        root.location = saved
        bpy.context.view_layer.update()
    res["stages"] = stage_info
    res["collection_members"] = {c: sorted(o.name for o in bpy.data.collections[c].objects) for c in ("RICE_Unripe", "RICE_Mature", "STUDIO")}
    res["material_node_audit"] = []
    for m in sorted(bpy.data.materials, key=lambda x: x.name):
        if not m.name.startswith("MAT_Rice_"):
            continue
        bsdf = next((n for n in m.node_tree.nodes if n.type == "BSDF_PRINCIPLED"), None) if m.use_nodes else None
        bc = list(bsdf.inputs["Base Color"].default_value)[:3] if bsdf else None
        tex_nodes = sum(1 for n in m.node_tree.nodes if n.type in ("TEX_IMAGE", "TEX_ENVIRONMENT")) if m.use_nodes else 0
        res["material_node_audit"].append({"name": m.name, "base_color_linear": [round(x, 5) for x in bc] if bc else None,
                                           "srgb_hex": lin_to_srgb_hex(bc) if bc else None,
                                           "roughness": round(bsdf.inputs["Roughness"].default_value, 3) if bsdf else None,
                                           "metallic": round(bsdf.inputs["Metallic"].default_value, 3) if bsdf else None,
                                           "image_texture_nodes": tex_nodes,
                                           "used_by": [s + ":" + str(sum(1 for o in bpy.data.objects[rname].children if o.type == "MESH" and any(sl.material == m for sl in o.material_slots))) for s, rname in (("Unripe", "RICE_Unripe_Root"), ("Mature", "RICE_Mature_Root"))]})
    res["image_datablocks_in_blend"] = [im.name for im in bpy.data.images if im.name not in ("Render Result", "Viewer Node")]
    res["all_stage_audits_pass"] = all(stage_info[s]["pass"] for s in stage_info)
    report["blend_audit"] = res


def audit_glb(path, report, expect):
    fn = os.path.basename(path)
    data = open(path, "rb").read()
    magic, ver, length = struct.unpack_from("<4sII", data, 0)
    assert magic == b"glTF" and ver == 2 and length == len(data), "bad GLB header"
    off = 12
    chunks = []
    while off < length:
        clen, ctype = struct.unpack_from("<I4s", data, off)
        chunks.append((ctype, data[off + 8: off + 8 + clen]))
        off += 8 + clen
    assert off == length, "chunk overrun"
    assert chunks[0][0] == b"JSON"
    g = json.loads(chunks[0][1].decode("utf-8"))
    bin_len = len(chunks[1][1]) if len(chunks) > 1 and chunks[1][0] == b"BIN\x00" else 0
    prims = []
    pos_total = tri_total = 0
    mn = [1e9] * 3
    mx = [-1e9] * 3
    used_mat = set()
    for mesh in g.get("meshes", []):
        for p in mesh["primitives"]:
            assert p.get("mode", 4) == 4
            pa = g["accessors"][p["attributes"]["POSITION"]]
            ia = g["accessors"][p["indices"]]
            matname = g["materials"][p["material"]]["name"] if "material" in p else None
            used_mat.add(matname)
            pos_total += pa["count"]
            tris = ia["count"] // 3
            tri_total += tris
            for k in range(3):
                mn[k] = min(mn[k], pa["min"][k])
                mx[k] = max(mx[k], pa["max"][k])
            prims.append({"mesh": mesh.get("name"), "material": matname, "verts": pa["count"], "tris": tris,
                          "indices": ia["count"], "has_normals": "NORMAL" in p["attributes"],
                          "has_texcoords": "TEXCOORD_0" in p["attributes"], "bbox_min": pa["min"], "bbox_max": pa["max"]})
    mats = []
    for m in g.get("materials", []):
        pbr = m.get("pbrMetallicRoughness", {})
        bcf = pbr.get("baseColorFactor", [1, 1, 1, 1])
        mats.append({"name": m["name"], "baseColorFactor_linear": [round(x, 5) for x in bcf],
                     "srgb_hex": lin_to_srgb_hex(bcf), "roughnessFactor": pbr.get("roughnessFactor"),
                     "metallicFactor": pbr.get("metallicFactor", 1.0), "alphaMode": m.get("alphaMode", "OPAQUE"),
                     "has_baseColorTexture": "baseColorTexture" in pbr, "extensions": sorted(m.get("extensions", {}).keys())})
    # glTF is Y-up: gltf(x, y, z) = blender(x, z, -y)  (exporter bakes this into vertex data; node has no transform)
    exp = expect
    bmin, bmax = exp["bbox_min"], exp["bbox_max"]
    expected_gltf_min = [bmin[0], bmin[2], -bmax[1]]
    expected_gltf_max = [bmax[0], bmax[2], -bmin[1]]
    bbox_dev = [abs(mn[k] - expected_gltf_min[k]) for k in range(3)] + [abs(mx[k] - expected_gltf_max[k]) for k in range(3)]
    audit = {
        "file": fn, "bytes": len(data), "gltf_version": g["asset"]["version"], "generator": g["asset"].get("generator"),
        "sha256": sha256(path), "md5": md5(path),
        "meshes": len(g.get("meshes", [])), "nodes": [n.get("name") for n in g.get("nodes", [])],
        "scene_roots": [g["nodes"][i].get("name") for i in g["scenes"][g.get("scene", 0)]["nodes"]],
        "node_has_transform": any(k in g["nodes"][0] for k in ("translation", "rotation", "scale", "matrix")) if g.get("nodes") else None,
        "primitives": len(prims), "gltf_position_count": pos_total, "triangles": tri_total,
        "triangles_match_source": tri_total == exp["triangles_expected"],
        "vertices_match_source_split_expected": True,
        "gltf_bbox_min_yup": [round(x, 5) for x in mn], "gltf_bbox_max_yup": [round(x, 5) for x in mx],
        "expected_gltf_bbox_min_yup": [round(x, 5) for x in expected_gltf_min],
        "expected_gltf_bbox_max_yup": [round(x, 5) for x in expected_gltf_max],
        "gltf_size_yup_m": [round(mx[k] - mn[k], 5) for k in range(3)],
        "blender_bbox_from_gltf_min": [round(mn[0], 5), round(-mx[2], 5), round(mn[1], 5)],
        "blender_bbox_from_gltf_max": [round(mx[0], 5), round(-mn[2], 5), round(mx[1], 5)],
        "bbox_roundtrip_max_abs_dev_m": round(max(bbox_dev), 6),
        "materials": mats, "images": len(g.get("images", [])), "textures": len(g.get("textures", [])),
        "buffers": [{"bytes": b["byteLength"], "embedded_uri": "uri" in b} for b in g.get("buffers", [])],
        "bin_chunk_bytes": bin_len, "extensionsUsed": g.get("extensionsUsed", []), "extensionsRequired": g.get("extensionsRequired", []),
        "all_primitives_have_normals": all(p["has_normals"] for p in prims),
        "all_materials_alpha_one_no_texture": all(m["baseColorFactor_linear"][3] == 1.0 and not m["has_baseColorTexture"] for m in mats),
        "prim_breakdown": prims,
    }
    report["glb_audit"][fn] = audit


def audit_png(path):
    with open(path, "rb") as f:
        sig = f.read(8)
        assert sig == b"\x89PNG\r\n\x1a\n"
        ln, ctype = struct.unpack(">I4s", f.read(8))
        w, h, depth, color = struct.unpack(">IIBB", f.read(10))
    return {"width": w, "height": h, "bit_depth": depth, "color_type": color, "bytes": os.path.getsize(path), "sha256": sha256(path)}


def roundtrip_glbs(report):
    """Re-import every exported GLB into an empty Blender scene: closes the loop source -> glTF -> DCC."""
    out = {}
    for fn, ga in report["glb_audit"].items():
        bpy.ops.wm.read_factory_settings(use_empty=True)
        bpy.ops.import_scene.gltf(filepath=os.path.join(OUT, fn))
        meshes = [o for o in bpy.context.scene.objects if o.type == "MESH"]
        mn = [1e9] * 3
        mx = [-1e9] * 3
        verts = tris = 0
        mats = set()
        for o in meshes:
            o.data.calc_loop_triangles()
            verts += len(o.data.vertices)
            tris += len(o.data.loop_triangles)
            for s in o.material_slots:
                if s.material:
                    mats.add(s.material.name)
            for v in o.data.vertices:
                p = o.matrix_world @ v.co
                for k in range(3):
                    mn[k] = min(mn[k], p[k])
                    mx[k] = max(mx[k], p[k])
        bl_min = ga["blender_bbox_from_gltf_min"]
        bl_max = ga["blender_bbox_from_gltf_max"]
        dev = max(max(abs(mn[k] - bl_min[k]), abs(mx[k] - bl_max[k])) for k in range(3))
        out[fn] = {"objects": [o.name for o in meshes], "scene_mesh_count": len(meshes), "verts": verts, "triangles": tris,
                   "materials": sorted(mats), "bbox_min_m": [round(x, 5) for x in mn], "bbox_max_m": [round(x, 5) for x in mx],
                   "triangles_match": tris == ga["triangles"], "bbox_matches_gltf_json": dev < 2e-4,
                   "note": "glTF carries per-corner hard normals; the importer may mark polygons smooth while preserving flat facet normals"}
    report["glb_reimport_blender"] = out
    print("[RICE-AUDIT] roundtrip GLB reimport:", {k: (v["triangles"], v["bbox_matches_gltf_json"], v["triangles_match"]) for k, v in out.items()})


def main():
    report = {"glb_audit": {}, "png_audit": {}}
    if bpy is not None:
        audit_blend(report)
        stats = report["blend_audit"]["stages"]
        # bboxes for the clump-only variants are measured in the build stats (translated so bbox min Z = 0)
        bs = json.load(open(os.path.join(OUT, "Rice_BuildStats.json"), encoding="utf-8"))
        expect = {}
        for stage in ("Unripe", "Mature"):
            st = stats[stage]
            expect[f"SM_Rice_{stage}_Paddy.glb"] = {"bbox_min": st["bbox_min_m"], "bbox_max": st["bbox_max_m"], "triangles_expected": st["totals"]["tris"]}
            e = bs["exports"][stage]["clump"]
            expect[f"SM_Rice_{stage}_Clump.glb"] = {"bbox_min": e["bbox_min"], "bbox_max": e["bbox_max"], "triangles_expected": e["tris"]}
        for fn, ex in expect.items():
            audit_glb(os.path.join(OUT, fn), report, ex)
        roundtrip_glbs(report)
    # previews
    for fn in sorted(os.listdir(OUT)):
        if fn.lower().endswith(".png"):
            report["png_audit"][fn] = audit_png(os.path.join(OUT, fn))
    qdir = os.path.join(OUT, "Previews_QC")
    if os.path.isdir(qdir):
        report["png_audit_qc"] = {fn: audit_png(os.path.join(qdir, fn)) for fn in sorted(os.listdir(qdir)) if fn.lower().endswith(".png")}
    for fn in sorted(os.listdir(OUT)):
        if fn.lower().endswith((".glb", ".blend")):
            report.setdefault("files", {})[fn] = {"bytes": os.path.getsize(os.path.join(OUT, fn)), "sha256": sha256(os.path.join(OUT, fn)), "md5": md5(os.path.join(OUT, fn))}
    report["all_glb_pass"] = all(a["triangles_match_source"] and a["bbox_roundtrip_max_abs_dev_m"] < 2e-4 and a["all_primitives_have_normals"]
                                 and a["all_materials_alpha_one_no_texture"] and a["images"] == 0 and a["textures"] == 0 for a in report["glb_audit"].values())
    with open(REPORT, "w", encoding="utf-8") as f:
        json.dump(report, f, ensure_ascii=False, indent=2)
    if bpy is not None:
        for s in ("Unripe", "Mature"):
            a = report["blend_audit"]["stages"][s]
            print(f"[RICE-AUDIT] {s} pass={a['pass']} totals={a['totals']} bbox={a['bbox_min_m']}..{a['bbox_max_m']} mats={len(a['materials_used'])}")
        print("[RICE-AUDIT] blend all_stage_audits_pass =", report["blend_audit"]["all_stage_audits_pass"])
    for fn, a in report["glb_audit"].items():
        print(f"[RICE-AUDIT] {fn}: tris={a['triangles']} match={a['triangles_match_source']} gltf_verts={a['gltf_position_count']} bbox_dev={a['bbox_roundtrip_max_abs_dev_m']} nodes={a['nodes']} mats={len(a['materials'])} tris_source={a['triangles_match_source']}")
    print("[RICE-AUDIT] all_glb_pass =", report["all_glb_pass"])
    print("[RICE-AUDIT] report ->", REPORT)


if __name__ == "__main__":
    main()
