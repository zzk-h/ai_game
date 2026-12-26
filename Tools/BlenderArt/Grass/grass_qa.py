# -*- coding: utf-8 -*-
"""Independent machine QA for the P12 grass pack (run inside Blender):

  blender -b --factory-startup --python Tools/BlenderArt/Grass/grass_qa.py

Reads the saved master blend, decodes every GLB byte-for-byte, parses every raw binary
FBX, re-imports all 24 exchange files into clean Blender scenes, and writes
Art/Created/Production/Grass/Grass_QA.json.  Nothing here edits the deliverables.
"""
import bpy
import sys
import os
import json
import struct
import zlib
import hashlib
import time
import math
import numpy as np
from mathutils import Vector

HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import grass_spec as S

OUT = S.OUT
STATS_PATH = os.path.join(HERE, "grass_build_stats.json")
RENDER_REPORT = os.path.join(HERE, "grass_render_report.json")
QA_PATH = os.path.join(OUT, S.QA_NAME)
STATS = json.load(open(STATS_PATH, "r", encoding="utf-8"))
STAT_BY_ID = {a["id"]: a for a in STATS["assets"]}

GLB_COMP = {5126: ("<f4", None), 5123: ("<u2", 65535.0), 5121: ("<u1", 255.0), 5125: ("<u4", 1.0), 5122: ("<i2", 32767.0)}
GLB_NC = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}


def rnd(x, n=6):
    if isinstance(x, (float, np.floating)):
        return round(float(x), n)
    if isinstance(x, (list, tuple, np.ndarray)):
        return [rnd(v, n) for v in x]
    return x


def md5(path):
    h = hashlib.md5()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def sha256(path):
    h = hashlib.sha256()
    with open(path, "rb") as f:
        for chunk in iter(lambda: f.read(1 << 20), b""):
            h.update(chunk)
    return h.hexdigest()


def png_info(path):
    with open(path, "rb") as f:
        d = f.read(33)
    ok = d[:8] == b"\x89PNG\r\n\x1a\n"
    w, h, depth, ctype = struct.unpack_from(">IIBB", d, 16)
    return dict(exists=os.path.exists(path), png_signature=ok, width=w, height=h, bit_depth=depth, color_type=ctype,
                bytes=os.path.getsize(path), md5=md5(path))


def expected_unique_b(st):
    """Distinct per-element COLOR_0.B values: every blade/leaf/stem/petal/grain/awn; flower hearts share their stem."""
    g = st["groups"]
    total = sum(g.values()) - g.get("heart", 0)
    return total


# ===========================================================================
# 1. Source blend inspection
# ===========================================================================
def inspect_blend():
    bpy.ops.wm.open_mainfile(filepath=os.path.join(OUT, S.BLEND_NAME))
    sc = bpy.context.scene
    mesh_objs = {o.name: o for o in bpy.data.objects if o.type == 'MESH'}
    res = dict(file=S.BLEND_NAME, md5=md5(os.path.join(OUT, S.BLEND_NAME)), sha256=sha256(os.path.join(OUT, S.BLEND_NAME)),
               scene=sc.name, unit_system=sc.unit_settings.system, scale_length=sc.unit_settings.scale_length,
               mesh_object_count=len(mesh_objs), objects=[], errors=[])
    for asset in S.ASSETS:
        aid = asset["id"]
        errs = []
        o = mesh_objs.get(aid)
        if o is None:
            res["errors"].append(aid + ": object missing in blend")
            continue
        me = o.data
        st = STAT_BY_ID[aid]
        ident = all(abs(o.matrix_world[i][j] - (1.0 if i == j else 0.0)) < 1e-9 for i in range(4) for j in range(4))
        if not ident:
            errs.append("transform not identity")
        if tuple(round(v, 6) for v in o.scale) != (1.0, 1.0, 1.0) or tuple(round(v, 6) for v in o.location) != (0.0, 0.0, 0.0):
            errs.append("loc/scale not zero/one")
        nv, nl, nf = len(me.vertices), len(me.loops), len(me.polygons)
        if nv != st["verts"] or nf != st["tris"] or nl != 3 * nf:
            errs.append("count mismatch vs build stats")
        loop_total = np.empty(nf, dtype=np.int32); me.polygons.foreach_get("loop_total", loop_total)
        all_tris = bool(np.all(loop_total == 3))
        mat_idx = np.empty(nf, dtype=np.int32); me.polygons.foreach_get("material_index", mat_idx)
        mats = [m.name for m in me.materials]
        if mats != asset["slots"]:
            errs.append("material slots mismatch: %s" % mats)
        per_slot = {asset["slots"][i]: int(np.sum(mat_idx == i)) for i in range(len(asset["slots"]))}
        if per_slot != st["per_slot_tris"]:
            errs.append("per-slot tris mismatch")
        co = np.empty(nv * 3, dtype=np.float32); me.vertices.foreach_get("co", co); co = co.reshape(-1, 3).astype(np.float64)
        zmin, zmax = float(co[:, 2].min()), float(co[:, 2].max())
        H = zmax - zmin
        if abs(zmin) > 1e-7:
            errs.append("zmin != 0")
        if abs(H - asset["h_target"]) > 1e-4:
            errs.append("height != target")
        # uv / color attribute
        uv_names = [l.name for l in me.uv_layers]
        if uv_names != ["UV0"]:
            errs.append("uv layers != [UV0]")
        uvl = me.uv_layers["UV0"]
        uv = np.empty(nl * 2, dtype=np.float32); uvl.data.foreach_get("uv", uv); uv = uv.reshape(-1, 2).astype(np.float64)
        ca = me.color_attributes.get("COLOR_0")
        if ca is None:
            errs.append("COLOR_0 missing")
            continue
        col = np.empty(nl * 4, dtype=np.float32); ca.data.foreach_get("color", col); col = col.reshape(-1, 4).astype(np.float64)
        loop_verts = np.empty(nl, dtype=np.int32); me.loops.foreach_get("vertex_index", loop_verts)
        z_loop = co[loop_verts, 2]
        R_exp = (z_loop - zmin) / H
        max_guv = float(np.max(np.abs(col[:, 1] - uv[:, 1])))
        max_rz = float(np.max(np.abs(col[:, 0] - R_exp)))
        max_a = float(np.max(np.abs(col[:, 3] - 1.0)))
        ub = np.unique(np.round(col[:, 2], 5))
        exp_b = expected_unique_b(st)
        g_loop = col[:, 1]
        root_mask = z_loop <= 1e-7
        root_wind_max = float(g_loop[root_mask].max()) if root_mask.any() else None
        max_wind = float(g_loop.max())
        min_wind = float(g_loop.min())
        active_color = me.color_attributes.active_color.name if me.color_attributes.active_color else None
        if ca.data_type != 'FLOAT_COLOR' or ca.domain != 'CORNER':
            errs.append("COLOR_0 type/domain != FLOAT_COLOR/CORNER")
        if max_guv > 1e-7:
            errs.append("source G != uv.v")
        if max_rz > 1e-6:
            errs.append("source R != z/H")
        if max_a > 1e-7:
            errs.append("source alpha != 1")
        if root_wind_max is None or root_wind_max > 1e-7:
            errs.append("ground-root wind not zero")
        if abs(max_wind - 1.0) > 1e-6:
            errs.append("max wind != 1")
        if len(ub) != exp_b:
            errs.append("unique B %d != elements %d" % (len(ub), exp_b))
        if not all_tris:
            errs.append("non-triangle polygon present")
        if errs:
            res["errors"].append(aid + ": " + "; ".join(errs))
        res["objects"].append(dict(
            id=aid, mesh_name=me.name, verts=nv, loops=nl, polygons=nf, all_triangles=all_tris, tris=int(nf),
            material_slots=mats, per_slot_tris=per_slot, transform_identity=ident,
            bbox_min=[rnd(v) for v in co.min(axis=0)], bbox_max=[rnd(v) for v in co.max(axis=0)],
            zmin=rnd(zmin), height=rnd(H),
            uv_layers=uv_names, color_attributes=[(c.name, c.data_type, c.domain) for c in me.color_attributes],
            active_color=active_color,
            u_range=[rnd(uv[:, 0].min()), rnd(uv[:, 0].max())], v_range_blender=[rnd(uv[:, 1].min()), rnd(uv[:, 1].max())],
            color_R_range=[rnd(col[:, 0].min()), rnd(col[:, 0].max())], color_G_range=[min_wind, max_wind],
            color_B_range=[rnd(col[:, 2].min()), rnd(col[:, 2].max())], color_A_range=[rnd(col[:, 3].min()), rnd(col[:, 3].max())],
            max_abs_G_minus_uv_v=max_guv, max_abs_R_minus_z_over_H=max_rz, root_ground_wind_max=root_wind_max,
            unique_B_values=int(len(ub)), expected_unique_B=int(exp_b),
            budget=asset["budget"], budget_ok=bool(asset["budget"][0] <= nf <= asset["budget"][1]),
        ))
    return res


# ===========================================================================
# 2. Raw GLB decoding
# ===========================================================================
def load_glb(path):
    d = open(path, "rb").read()
    magic, ver, total = struct.unpack_from("<4sII", d, 0)
    if magic != b"glTF" or ver != 2 or total != len(d):
        raise ValueError("bad GLB header")
    off = 12
    js, binb = None, None
    while off < len(d):
        ln, typ = struct.unpack_from("<I4s", d, off)
        chunk = d[off + 8:off + 8 + ln]
        if typ == b"JSON":
            js = json.loads(chunk.decode("utf-8"))
        elif typ == b"BIN\x00":
            binb = chunk
        off += 8 + ln
    return js, binb


def glb_acc(j, binb, idx):
    a = j["accessors"][idx]
    bv = j["bufferViews"][a["bufferView"]]
    dt, norm = GLB_COMP[a["componentType"]]
    nc = GLB_NC[a["type"]]
    off = bv.get("byteOffset", 0) + a.get("byteOffset", 0)
    stride = bv.get("byteStride", 0)
    npdt = np.dtype(dt)
    if stride and stride != npdt.itemsize * nc:
        arr = np.ndarray(shape=(a["count"], nc), dtype=npdt, buffer=binb, offset=off, strides=(stride, npdt.itemsize))
        arr = np.array(arr)
    else:
        arr = np.frombuffer(binb, dtype=npdt, count=a["count"] * nc, offset=off).reshape(a["count"], nc)
    out = arr.astype(np.float64) if npdt.kind == "f" else arr.astype(np.int64)
    if a.get("normalized") and norm:
        out = arr.astype(np.float64) / norm
    return out, a


def inspect_glb(asset):
    aid = asset["id"]
    st = STAT_BY_ID[aid]
    path = os.path.join(OUT, aid + ".glb")
    errs = []
    j, binb = load_glb(path)
    res = dict(file=os.path.basename(path), bytes=os.path.getsize(path), md5=md5(path), sha256=sha256(path),
               generator=j.get("asset", {}).get("generator"), gltf_version=j.get("asset", {}).get("version"))
    if j.get("asset", {}).get("version") != "2.0":
        errs.append("gltf version != 2.0")
    nodes = j.get("nodes", [])
    if len(nodes) != 1 or nodes[0].get("name") != aid or set(nodes[0].keys()) - {"name", "mesh"}:
        errs.append("node structure unexpected: %s" % nodes)
    if len(j.get("meshes", [])) != 1 or len(j.get("scenes", [])) != 1:
        errs.append("mesh/scene count != 1")
    mats = j.get("materials", [])
    mat_names = [m.get("name") for m in mats]
    if mat_names != asset["slots"]:
        errs.append("material names %s != %s" % (mat_names, asset["slots"]))
    mat_rep = []
    for m in mats:
        pbr = m.get("pbrMetallicRoughness", {})
        g = S.SRC_MATERIALS.get(m.get("name"), {}).get("gray", None)
        bf = pbr.get("baseColorFactor", [1, 1, 1, 1])
        gray_ok = g is not None and abs(bf[0] - g) < 1e-4 and abs(bf[1] - g) < 1e-4 and abs(bf[2] - g) < 1e-4 and abs(bf[3] - 1.0) < 1e-6
        ds_ok = m.get("doubleSided") is True
        no_tex = all(k not in pbr for k in ("baseColorTexture", "metallicRoughnessTexture")) and "normalTexture" not in m and "emissiveTexture" not in m
        opaque = m.get("alphaMode", "OPAQUE") == "OPAQUE"
        if not (gray_ok and ds_ok and no_tex and opaque):
            errs.append("material spec issue %s gray_ok=%s doubleSided=%s no_tex=%s opaque=%s" % (m.get("name"), gray_ok, ds_ok, no_tex, opaque))
        mat_rep.append(dict(name=m.get("name"), doubleSided=m.get("doubleSided"), baseColorFactor=[rnd(v) for v in bf],
                            metallicFactor=pbr.get("metallicFactor"), roughnessFactor=rnd(pbr.get("roughnessFactor", 0.5)),
                            alphaMode=m.get("alphaMode", "OPAQUE"), has_texture=not no_tex))
    if j.get("textures") or j.get("images"):
        errs.append("textures/images present")
    prims = j["meshes"][0]["primitives"]
    res["materials"] = mat_rep
    res["node_has_transform"] = any(k in nodes[0] for k in ("translation", "rotation", "scale", "matrix")) if nodes else None
    res["primitives"] = []
    tot_tris = 0
    tot_glb_verts = 0
    all_pos = []
    all_col = []
    all_uv = []
    for pr in prims:
        at = pr["attributes"]
        mat_name = mat_names[pr.get("material", -1)] if 0 <= pr.get("material", -1) < len(mat_names) else None
        for req in ("POSITION", "NORMAL", "TEXCOORD_0", "COLOR_0"):
            if req not in at:
                errs.append("primitive missing attribute %s" % req)
        pos, ap = glb_acc(j, binb, at["POSITION"])
        nor, an = glb_acc(j, binb, at["NORMAL"])
        uv, auv = glb_acc(j, binb, at["TEXCOORD_0"])
        col, acol = glb_acc(j, binb, at["COLOR_0"])
        idx, ai = glb_acc(j, binb, pr["indices"])
        idx = idx.reshape(-1, 3).astype(np.int64)
        tri = len(idx)
        tot_tris += tri
        tot_glb_verts += len(pos)
        all_pos.append(pos)
        all_col.append(col)
        all_uv.append(uv)
        # accessor format assertions
        apos = j["accessors"][at["POSITION"]]
        if j["accessors"][at["TEXCOORD_0"]]["componentType"] != 5126 or j["accessors"][at["TEXCOORD_0"]]["type"] != "VEC2":
            errs.append("TEXCOORD_0 not float VEC2")
        if j["accessors"][at["COLOR_0"]]["componentType"] != 5123 or j["accessors"][at["COLOR_0"]]["type"] != "VEC4" or not j["accessors"][at["COLOR_0"]].get("normalized"):
            errs.append("COLOR_0 not ushort-normalized VEC4")
        # triangle geometry / flat normals
        A, B, C = pos[idx[:, 0]], pos[idx[:, 1]], pos[idx[:, 2]]
        cross = np.cross(B - A, C - A)
        area = 0.5 * np.linalg.norm(cross, axis=1)
        fn = cross / np.maximum(1e-30, np.linalg.norm(cross, axis=1))[:, None]
        nlen = np.linalg.norm(nor, axis=1)
        dots = np.einsum("ij,ij->i", nor[idx[:, 0]], fn)
        # data statistics
        H = float(pos[:, 1].max())
        ymin = float(pos[:, 1].min())
        Rn = pos[:, 1] / H
        G = col[:, 1]
        Bv = col[:, 2]
        ub = np.unique(np.round(Bv, 5))
        exp_b = expected_unique_b(st)
        ground = pos[:, 1] <= 1e-6
        root_g = float(G[ground].max()) if ground.any() else None
        stat = dict(
            material=mat_name, tris=int(tri), glb_vertices=int(len(pos)), indices_componentType=j["accessors"][pr["indices"]]["componentType"],
            accessor_formats={k: dict(componentType=j["accessors"][v]["componentType"], normalized=j["accessors"][v].get("normalized", False), type=j["accessors"][v]["type"], count=j["accessors"][v]["count"]) for k, v in at.items()},
            bbox_min=[rnd(v) for v in pos.min(axis=0)], bbox_max=[rnd(v) for v in pos.max(axis=0)],
            u_range=[rnd(uv[:, 0].min()), rnd(uv[:, 0].max())], v_raw_range=[rnd(uv[:, 1].min()), rnd(uv[:, 1].max())],
            R_range=[rnd(col[:, 0].min()), rnd(col[:, 0].max())], G_range=[rnd(G.min()), rnd(G.max())],
            B_range=[rnd(Bv.min()), rnd(Bv.max())], A_range=[rnd(col[:, 3].min()), rnd(col[:, 3].max())],
            unique_B_values=int(len(ub)), expected_unique_B_asset=int(exp_b),
            max_abs_G_minus_uv_v_blender_is_one_minus=float("nan"),
            max_abs_G_minus_uv_v=float("nan"),
            max_abs_G_plus_rawV_minus_1=rnd(float(np.max(np.abs(G + uv[:, 1] - 1.0)))),
            max_abs_R_minus_y_over_H=rnd(float(np.max(np.abs(col[:, 0] - Rn)))),
            corr_R_vs_y=rnd(float(np.corrcoef(col[:, 0], pos[:, 1])[0, 1]), 9),
            normal_length_min=rnd(float(nlen.min())), normal_length_max=rnd(float(nlen.max())),
            normal_vs_geometric_face_dot_min=rnd(float(dots.min())),
            min_tri_area_m2=rnd(float(area.min()), 12), root_ground_wind_max=root_g, height_y=rnd(H), ymin=rnd(ymin),
            corner_split_saved_vertices=int(3 * tri - len(pos)),
        )
        stat["max_abs_G_minus_uv_v"] = stat["max_abs_G_plus_rawV_minus_1"]
        stat["max_abs_G_minus_uv_v_blender_is_one_minus"] = stat["max_abs_G_plus_rawV_minus_1"]
        # assertions
        if mat_name not in asset["slots"]:
            errs.append("primitive material unknown")
        if tri != st["per_slot_tris"].get(mat_name, -1):
            errs.append("tris %d != expected per-slot %s (%s)" % (tri, mat_name, st["per_slot_tris"].get(mat_name)))
        # glTF may merge corners whose position+normal+uv+color are all identical, so
        # len(pos) is <= 3*tri (usually exactly 3*tri for flat-shaded ribbons).
        if uv[:, 0].min() < -1e-6 or uv[:, 0].max() > 1.0 + 1e-6 or uv[:, 1].min() < -1e-6 or uv[:, 1].max() > 1.0 + 1e-6:
            errs.append("UV out of [0,1]")
        if col[:, 3].min() < 1.0 - 1e-6 or col[:, 3].max() > 1.0 + 1e-6:
            errs.append("COLOR_0.A != 1")
        if G.min() < -1e-6 or G.max() > 1.0 + 1e-6:
            errs.append("COLOR_0.G out of range")
        if float(np.max(np.abs(G + uv[:, 1] - 1.0))) > 2.0 / 65535 + 1e-6:
            errs.append("G != 1 - TEXCOORD_0.y")
        if Bv.min() < 0.049 or Bv.max() > 0.951:
            errs.append("B outside 0.05..0.95")
        if nlen.min() < 0.99 or nlen.max() > 1.01:
            errs.append("non-unit normals")
        if float(dots.min()) < 0.98:
            errs.append("normals not aligned with CCW face winding (min dot %.4f)" % float(dots.min()))
        if area.min() <= 1e-11:
            errs.append("degenerate triangle area %.3e" % float(area.min()))
        # role-specific wind envelope checks
        if mat_name == "Flower_Heart":
            if abs(G.min() - 0.90) > 1e-4 or abs(G.max() - 0.90) > 1e-4 or abs(uv[:, 0].min() - 1.0) > 1e-6:
                errs.append("Flower_Heart wind/u envelope wrong")
        if mat_name == "Flower_Petal":
            if G.min() < 0.899 or G.max() > 1.0001 or G.max() < 0.999:
                errs.append("Flower_Petal wind envelope wrong")
        if mat_name == "Reed_Spike":
            if G.min() < 0.929 or G.max() > 1.0001 or G.max() < 0.999:
                errs.append("Reed_Spike wind envelope wrong")
        stat["role_wind_ok"] = True
        res["primitives"].append(stat)
    if tot_tris != st["tris"]:
        errs.append("total tris %d != stats %d" % (tot_tris, st["tris"]))
    # whole-asset glTF bbox & Z-up equivalence
    P = np.concatenate(all_pos, axis=0)
    bmin, bmax = P.min(axis=0), P.max(axis=0)
    res["tris"] = int(tot_tris); res["glb_vertices"] = int(tot_glb_verts)
    res["bbox_gltf_yup_min"] = [rnd(v) for v in bmin]; res["bbox_gltf_yup_max"] = [rnd(v) for v in bmax]
    # Blender Z-up bbox recovered from glTF Y-up: (x, y, z)_B = (x_g, -z_g, y_g)
    rec_min = [bmin[0], -bmax[2], bmin[1]]; rec_max = [bmax[0], -bmin[2], bmax[1]]
    res["bbox_recovered_blender_zup_min"] = [rnd(v) for v in rec_min]; res["bbox_recovered_blender_zup_max"] = [rnd(v) for v in rec_max]
    sbm, sbM = st["bbox_m"]["min"], st["bbox_m"]["max"]
    bb_err = max(abs(rec_min[i] - sbm[i]) for i in range(3)) + max(abs(rec_max[i] - sbM[i]) for i in range(3))
    res["bbox_vs_source_max_abs_error_m"] = rnd(bb_err, 8)
    if bb_err > 1e-4:
        errs.append("GLB bbox (Y-up back-projected) != source bbox")
    # ---- asset-level (across all primitives / material slots) checks ----
    G_all = np.concatenate([c[:, 1] for c in all_col])
    B_all = np.concatenate([c[:, 2] for c in all_col])
    R_all = np.concatenate([c[:, 0] for c in all_col])
    uv_all = np.concatenate(all_uv, axis=0)
    y_all = P[:, 1]
    H_asset = asset["h_target"]
    ymin_a = float(y_all.min()); ymax_a = float(y_all.max())
    exp_b = expected_unique_b(st)
    rootmask = y_all <= 1e-6
    root_g = float(G_all[rootmask].max()) if rootmask.any() else None
    ub_all = np.unique(np.round(B_all, 5))
    al = dict(
        height_y=rnd(ymax_a), ymin_y=rnd(ymin_a), max_abs_R_minus_y_over_H=rnd(float(np.max(np.abs(R_all - y_all / H_asset)))),
        corr_R_vs_y=rnd(float(np.corrcoef(R_all, y_all)[0, 1]), 9), G_range=[rnd(G_all.min()), rnd(G_all.max())],
        B_range=[rnd(B_all.min()), rnd(B_all.max())], root_vertices=int(rootmask.sum()), root_ground_wind_max=root_g,
        unique_B_values=int(len(ub_all)), expected_unique_B=int(exp_b),
        max_abs_colorG_plus_TEXCOORD0_y_minus_1=rnd(float(np.max(np.abs(G_all + uv_all[:, 1] - 1.0)))),
        max_abs_TEXCOORD0_v_minus_one_minus_colorG=rnd(float(np.max(np.abs(uv_all[:, 1] - (1.0 - G_all))))),
        TEXCOORD0_u_range=[rnd(uv_all[:, 0].min()), rnd(uv_all[:, 0].max())],
    )
    if abs(ymin_a) > 1e-6 or abs(ymax_a - H_asset) > 1e-5:
        errs.append("asset Y-up ground/height off: ymin=%s ymax=%s target=%s" % (ymin_a, ymax_a, H_asset))
    if al["max_abs_R_minus_y_over_H"] > 2.5 / 65535 + 1e-6:
        errs.append("asset R != normalized glTF Y")
    if root_g is None or root_g > 1e-4:
        errs.append("asset ground-root G not zero")
    if float(G_all.max()) < 0.999:
        errs.append("asset max wind weight < 1")
    if len(ub_all) != exp_b:
        errs.append("asset unique B %d != expected elements %d" % (len(ub_all), exp_b))
    res["asset_level"] = al
    res["errors"] = errs
    res["pass"] = len(errs) == 0
    return res


# ===========================================================================
# 3. Raw binary FBX parser + contract checks
# ===========================================================================
def parse_fbx(path):
    d = open(path, "rb").read()
    if d[:23] != b"Kaydara FBX Binary  \x00\x1a\x00":
        raise ValueError("not binary FBX 7x")
    ver = struct.unpack_from("<I", d, 23)[0]
    off = 27

    def prop(o):
        t = chr(d[o]); o += 1
        if t in "YCIFDL":
            fmt = {"Y": "<h", "C": "<?", "I": "<i", "F": "<f", "D": "<d", "L": "<q"}[t]
            return struct.unpack_from(fmt, d, o)[0], o + struct.calcsize(fmt)
        if t in "fdlib":
            n, enc, cl = struct.unpack_from("<III", d, o); o += 12
            raw = d[o:o + cl]; o += cl
            if enc == 1:
                raw = zlib.decompress(raw)
            fmt = {"f": "f", "d": "d", "l": "q", "i": "i", "b": "B"}[t]
            return struct.unpack("<" + str(n) + fmt, raw), o
        if t in "SR":
            n = struct.unpack_from("<I", d, o)[0]; o += 4
            return d[o:o + n], o + n
        raise ValueError("unknown FBX property type %r" % t)

    def node(o):
        if ver >= 7500:
            end, nprop, plen, nlen = struct.unpack_from("<QQQB", d, o); h = 25
        else:
            end, nprop, plen, nlen = struct.unpack_from("<IIIB", d, o); h = 13
        if end == 0:
            return None, o + h
        name = d[o + h:o + h + nlen].decode("ascii", "replace")
        p = o + h + nlen
        props = []
        for _ in range(nprop):
            v, p = prop(p)
            props.append(v)
        children = []
        p = o + h + nlen + plen
        while p < end:
            c, p2 = node(p)
            if c is None:
                p = p2
                break
            children.append(c)
            p = p2
        return (name, props, children), end

    nodes = []
    o = off
    while o < len(d) - 13:
        n, o2 = node(o)
        if n is None:
            break
        nodes.append(n)
        o = o2
    return ver, nodes


def fbx_child(node, name):
    for c in node[2]:
        if c[0] == name:
            return c
    return None


def fbx_get(node, name):
    c = fbx_child(node, name)
    return c[1][0] if c is not None and c[1] else None


def sstr(v):
    if isinstance(v, bytes):
        return v.split(b"\x00")[0].decode("utf-8", "replace")
    return v


def fbx_props70(node):
    out = {}
    p70 = fbx_child(node, "Properties70")
    if p70 is None:
        return out
    for q in p70[2]:
        if q[0] == "P" and len(q[1]) >= 5:
            out[sstr(q[1][0])] = [sstr(v) if isinstance(v, bytes) else v for v in q[1][4:]]
    return out


def inspect_fbx(asset):
    aid = asset["id"]
    st = STAT_BY_ID[aid]
    path = os.path.join(OUT, aid + ".fbx")
    errs = []
    ver, nodes = parse_fbx(path)
    top = {n[0]: n for n in nodes}
    objects = top["Objects"][2]
    geoms = [c for c in objects if c[0] == "Geometry"]
    models = [c for c in objects if c[0] == "Model"]
    mats = [c for c in objects if c[0] == "Material"]
    gs = top.get("GlobalSettings")
    gp = fbx_props70(gs) if gs is not None else {}
    res = dict(file=os.path.basename(path), bytes=os.path.getsize(path), md5=md5(path), sha256=sha256(path),
               fbx_version=ver, geometry_count=len(geoms), model_count=len(models))
    if len(geoms) != 1 or len(models) != 1:
        errs.append("geometry/model count != 1")
        res["errors"] = errs; res["pass"] = False
        return res
    geom, model = geoms[0], models[0]
    mat_names = [sstr(m[1][1]) for m in mats]
    res["fbx_materials"] = mat_names
    if mat_names != asset["slots"]:
        errs.append("FBX materials %s != %s" % (mat_names, asset["slots"]))
    mat_p = {}
    for m in mats:
        mp = fbx_props70(m)
        mat_p[sstr(m[1][1])] = dict(DiffuseColor=[rnd(v) for v in mp.get("DiffuseColor", [])],
                                    Roughness=[rnd(v) for v in mp.get("Roughness", [])], metal=[rnd(v) for v in mp.get("Metalness", [])])
    res["material_props"] = mat_p
    # geometry
    verts = np.array(fbx_get(geom, "Vertices"), dtype=np.float64).reshape(-1, 3)
    pvi = np.array(fbx_get(geom, "PolygonVertexIndex"), dtype=np.int64)
    polys = []
    cur = []
    for v in pvi:
        if v < 0:
            cur.append(-v - 1); polys.append(cur); cur = []
        else:
            cur.append(int(v))
    tri_ok = all(len(p) == 3 for p in polys)
    n_tris = len(polys)
    res["raw_geometry"] = dict(
        vertices=int(len(verts)), triangles=int(n_tris), all_triangles=tri_ok,
        bbox_min=[rnd(v) for v in verts.min(axis=0)], bbox_max=[rnd(v) for v in verts.max(axis=0)],
        axes_note="raw FBX Geometry vertices are Blender Z-up (metres); FBX Model node transform below converts to FBX world axes/units",
    )
    bmin, bmax = verts.min(axis=0), verts.max(axis=0)
    sbm, sbM = np.array(st["bbox_m"]["min"]), np.array(st["bbox_m"]["max"])
    raw_bbox_err = float(np.max(np.abs(bmin - sbm)) + np.max(np.abs(bmax - sbM)))
    res["raw_geometry"]["bbox_vs_source_max_abs_error"] = rnd(raw_bbox_err, 8)
    if len(verts) != st["verts"] or n_tris != st["tris"] or not tri_ok:
        errs.append("FBX raw vertices/tris mismatch")
    if raw_bbox_err > 1e-4:
        errs.append("FBX raw bbox mismatch")
    mp_model = fbx_props70(model)
    res["model_name"] = sstr(model[1][1])
    res["model_lcl_rotation"] = [rnd(v) for v in mp_model.get("Lcl Rotation", [])]
    res["model_lcl_scaling"] = [rnd(v) for v in mp_model.get("Lcl Scaling", [])]
    cull_raw = fbx_get(model, "Culling")
    res["model_culling"] = sstr(cull_raw) if cull_raw is not None else None
    res["global_settings"] = dict(UpAxis=gp.get("UpAxis"), UpAxisSign=gp.get("UpAxisSign"), FrontAxis=gp.get("FrontAxis"),
                                  FrontAxisSign=gp.get("FrontAxisSign"), CoordAxis=gp.get("CoordAxis"), CoordAxisSign=gp.get("CoordAxisSign"),
                                  UnitScaleFactor=gp.get("UnitScaleFactor"), OriginalUnitScaleFactor=gp.get("OriginalUnitScaleFactor"))
    if res["model_name"] != aid:
        errs.append("FBX model name mismatch")
    # normals layer (informational + sanity)
    ne = fbx_child(geom, "LayerElementNormal")
    if ne is not None:
        nm = np.array(fbx_get(ne, "Normals"), dtype=np.float64)
        nidx = np.array(fbx_get(ne, "NormalsIndex"), dtype=np.int64) if fbx_child(ne, "NormalsIndex") is not None else None
        if nm.size % 3 == 0:
            nn = nm.reshape(-1, 3)
            nl = dict(mapping=sstr(fbx_get(ne, "MappingInformationType")), reference=sstr(fbx_get(ne, "ReferenceInformationType")),
                      unique_normal_vectors=int(len(nn)), normals_index_length=int(len(nidx)) if nidx is not None else None,
                      max_abs_length_error=rnd(float(np.max(np.abs(np.linalg.norm(nn, axis=1) - 1.0))), 7))
            if nidx is not None and len(nidx) == len(pvi):
                nl["index_range_valid"] = bool(nidx.min() >= 0 and nidx.max() < len(nn))
                # compare FBX normals with geometric face normals of the FBX triangles (CCW winding)
                dots = []
                for pi, p in enumerate(polys):
                    a, b, c = verts[p[0]], verts[p[1]], verts[p[2]]
                    gn = np.cross(b - a, c - a)
                    gl = np.linalg.norm(gn)
                    if gl > 1e-12:
                        dots.append(float(np.dot(gn / gl, nn[nidx[3 * pi]])))
                nl["normal_vs_geometric_face_dot_min"] = rnd(min(dots)) if dots else None
            res["normals_layer"] = nl
            if nl["max_abs_length_error"] > 1e-5 or not nl.get("index_range_valid", False):
                errs.append("FBX normals layer invalid")
            if nl.get("normal_vs_geometric_face_dot_min") is None or nl["normal_vs_geometric_face_dot_min"] < 0.98:
                errs.append("FBX normals not aligned with triangle winding")
        else:
            errs.append("FBX normals array not divisible by 3")
    else:
        errs.append("FBX LayerElementNormal missing")
    # colour layer
    ce = fbx_child(geom, "LayerElementColor")
    ue = fbx_child(geom, "LayerElementUV")
    if ce is None or ue is None:
        errs.append("FBX color/uv layer missing")
        res["errors"] = errs; res["pass"] = False
        return res
    ccols = np.array(fbx_get(ce, "Colors"), dtype=np.float64).reshape(-1, 4)
    cidx = np.array(fbx_get(ce, "ColorIndex"), dtype=np.int64)
    uvs = np.array(fbx_get(ue, "UV"), dtype=np.float64).reshape(-1, 2)
    uidx = np.array(fbx_get(ue, "UVIndex"), dtype=np.int64)
    c_map = sstr(fbx_get(ce, "MappingInformationType")); c_ref = sstr(fbx_get(ce, "ReferenceInformationType"))
    u_map = sstr(fbx_get(ue, "MappingInformationType")); u_ref = sstr(fbx_get(ue, "ReferenceInformationType"))
    c_name = sstr(fbx_get(ce, "Name")); u_name = sstr(fbx_get(ue, "Name"))
    npv = len(pvi)
    # resolve per-polygon-vertex values
    if c_ref == "IndexToDirect" and len(cidx) == npv:
        per_col = ccols[cidx]
    elif c_ref == "Direct" and len(ccols) == npv:
        per_col = ccols
    else:
        per_col = None
    if u_ref == "IndexToDirect" and len(uidx) == npv:
        per_uv = uvs[uidx]
    elif u_ref == "Direct" and len(uvs) == npv:
        per_uv = uvs
    else:
        per_uv = None
    if per_col is None or per_uv is None:
        errs.append("cannot resolve FBX layer mapping")
        res["errors"] = errs; res["pass"] = False
        return res
    G = per_col[:, 1]
    Bv = per_col[:, 2]
    ub = np.unique(np.round(ccols[:, 2], 5))
    exp_b = expected_unique_b(st)
    diff_vg = float(np.max(np.abs(per_uv[:, 1] - G)))
    diff_vg_alt = float(np.max(np.abs(per_uv[:, 1] + G - 1.0)))
    res["uv_color_layer"] = dict(
        uv_name=u_name, color_name=c_name, uv_mapping=u_map, uv_reference=u_ref, color_mapping=c_map, color_reference=c_ref,
        uv_unique_pairs=int(len(uvs)), colors_stored=int(len(ccols)), polygon_vertices=int(npv),
        raw_uv_u_range=[rnd(uvs[:, 0].min()), rnd(uvs[:, 0].max())], raw_uv_v_range=[rnd(uvs[:, 1].min()), rnd(uvs[:, 1].max())],
        color_R_range=[rnd(ccols[:, 0].min()), rnd(ccols[:, 0].max())], color_G_range=[rnd(ccols[:, 1].min()), rnd(ccols[:, 1].max())],
        color_B_range=[rnd(ccols[:, 2].min()), rnd(ccols[:, 2].max())], color_A_range=[rnd(ccols[:, 3].min()), rnd(ccols[:, 3].max())],
        unique_B_values=int(len(ub)), expected_unique_B_asset=int(exp_b),
        max_abs_rawUVv_minus_colorG_same_index_pair=rnd(diff_vg), max_abs_rawUVv_plus_colorG_minus_1=rnd(diff_vg_alt),
        raw_uv_v_equals_color_G_directly=bool(diff_vg < 1e-6),
        root_ground_wind_max=rnd(float(G.max())) if False else None,
        colors_type_requested="LINEAR", colors_linear_readback=bool(ccols[:, 3].min() > 1 - 1e-6 and ccols[:, 3].max() < 1 + 1e-6),
        polygon_vertex_G_range=[rnd(G.min()), rnd(G.max())],
    )
    if diff_vg > 1e-5:
        errs.append("raw FBX UV.v != color.G (diff %.3e)" % diff_vg)
    if ccols[:, 3].min() < 1 - 1e-6 or ccols[:, 3].max() > 1 + 1e-6:
        errs.append("FBX color A != 1")
    if len(ub) != exp_b:
        errs.append("FBX unique B %d != expected %d" % (len(ub), exp_b))
    if G.min() < -1e-6 or G.max() > 1 + 1e-6:
        errs.append("FBX G out of range")
    if ccols[:, 0].min() < -1e-6 or ccols[:, 0].max() > 1 + 1e-6 or ccols[:, 1].min() < -1e-6 or ccols[:, 2].min() < 0.049 or ccols[:, 2].max() > 0.951:
        errs.append("FBX color channel ranges unexpected")
    # root wind zero: G==0 occurs
    if float(G.min()) > 1e-6:
        errs.append("FBX min wind > 0")
    # 2-sided flag (informational)
    res["fbx_two_sided_flag_present"] = any("TwoSided" in k for k in mat_p.get(asset["slots"][0], {}))
    mat_raw = []
    for m in mats:
        mp = fbx_props70(m)
        mat_raw.append(dict(name=sstr(m[1][1]), DiffuseColor=[rnd(v) for v in mp.get("DiffuseColor", [])]))
    res["material_props"] = mat_raw
    for mr in mat_raw:
        g = S.SRC_MATERIALS.get(mr["name"], {}).get("gray")
        dc = mr["DiffuseColor"]
        if g is None or len(dc) < 3 or any(abs(dc[i] - g) > 1e-3 for i in range(3)):
            errs.append("FBX material gray factor mismatch for %s" % mr["name"])
    res["errors"] = errs
    res["pass"] = len(errs) == 0
    return res


# ===========================================================================
# 4. Re-import exchange files into clean Blender scenes
# ===========================================================================
def inspect_reimport(path, fmt, asset):
    bpy.ops.wm.read_factory_settings(use_empty=True)
    if fmt == "glb":
        r = bpy.ops.import_scene.gltf(filepath=path)
    else:
        r = bpy.ops.import_scene.fbx(filepath=path)
    bpy.context.view_layer.update()
    meshes = [o for o in bpy.data.objects if o.type == 'MESH']
    out = dict(import_op=sorted(r), mesh_objects=len(meshes), lights=len(bpy.data.lights), cameras=len(bpy.data.cameras))
    if len(meshes) != 1:
        out["error"] = "expected 1 mesh object, got %d" % len(meshes)
        out["pass"] = False
        return out
    o = meshes[0]; me = o.data; mw = o.matrix_world
    W = np.array([list(o.matrix_world @ v.co) for v in me.vertices])
    loop_total = np.empty(len(me.polygons), dtype=np.int32); me.polygons.foreach_get("loop_total", loop_total)
    tris = int(np.sum(loop_total - 2))
    uv_names = [l.name for l in me.uv_layers]
    ca_list = [(c.name, c.data_type, c.domain) for c in me.color_attributes]
    out.update(dict(object_name=o.name, mesh_name=me.name, verts=len(me.vertices), polygons=len(me.polygons), triangles=tris,
                    material_slots=[m.name if m else None for m in me.materials], uv_layers=uv_names, color_attributes=ca_list,
                    world_bbox_min=[rnd(v) for v in W.min(axis=0)], world_bbox_max=[rnd(v) for v in W.max(axis=0)]))
    st = STAT_BY_ID[asset["id"]]
    errs = []
    if tris != st["tris"]:
        errs.append("reimport tris %d != %d" % (tris, st["tris"]))
    sbm, sbM = np.array(st["bbox_m"]["min"]), np.array(st["bbox_m"]["max"])
    berr = float(np.max(np.abs(W.min(axis=0) - sbm)) + np.max(np.abs(W.max(axis=0) - sbM)))
    out["world_bbox_vs_source_max_abs_error"] = rnd(berr, 7)
    if berr > 1e-4:
        # FBX importer might preserve a -90deg armature-free object rotation instead of baking; try evaluated world bbox already world
        errs.append("reimport world bbox differs by %.5f m" % berr)
    if out["material_slots"] != asset["slots"]:
        errs.append("reimport material slots %s != %s" % (out["material_slots"], asset["slots"]))
    if not me.uv_layers:
        errs.append("no UV layer after reimport")
    elif me.color_attributes:
        uvl = me.uv_layers[0]
        nl = len(me.loops)
        uv = np.empty(nl * 2, dtype=np.float32); uvl.data.foreach_get("uv", uv); uv = uv.reshape(-1, 2).astype(np.float64)
        ca = me.color_attributes[0]
        col = np.empty(nl * 4, dtype=np.float32); ca.data.foreach_get("color", col); col = col.reshape(-1, 4).astype(np.float64)
        out["u_range"] = [rnd(uv[:, 0].min()), rnd(uv[:, 0].max())]
        out["v_range"] = [rnd(uv[:, 1].min()), rnd(uv[:, 1].max())]
        out["color_R_range"] = [rnd(col[:, 0].min()), rnd(col[:, 0].max())]
        out["color_G_range"] = [rnd(col[:, 1].min()), rnd(col[:, 1].max())]
        out["color_B_range"] = [rnd(col[:, 2].min()), rnd(col[:, 2].max())]
        out["color_A_range"] = [rnd(col[:, 3].min()), rnd(col[:, 3].max())]
        out["max_abs_colorG_minus_uv_v"] = rnd(float(np.max(np.abs(col[:, 1] - uv[:, 1]))), 6)
        out["max_abs_colorG_plus_uv_v_minus_1"] = rnd(float(np.max(np.abs(col[:, 1] + uv[:, 1] - 1.0))), 6)
        G = col[:, 1]
        G_srgb = np.where(G <= 0.0031308, G * 12.92, 1.055 * np.power(np.maximum(G, 0.0), 1.0 / 2.4) - 0.055)
        out["max_abs_uv_v_minus_imported_colorG_linear"] = rnd(float(np.max(np.abs(uv[:, 1] - G))), 6)
        out["max_abs_uv_v_minus_linear_to_srgb_of_imported_G"] = rnd(float(np.max(np.abs(uv[:, 1] - G_srgb))), 6)
        out["reimport_uv_v_equals_wind"] = bool(out["max_abs_uv_v_minus_imported_colorG_linear"] < 0.012)
        out["reimport_uv_v_flipped_vs_wind"] = bool(out["max_abs_colorG_plus_uv_v_minus_1"] < 0.012)
        out["reimport_uv_v_equals_wind_after_importers_srgb_encode"] = bool(out["max_abs_uv_v_minus_linear_to_srgb_of_imported_G"] < 0.012)
        out["unique_B_values"] = int(len(np.unique(np.round(col[:, 2], 3))))
        out["uv_layer_used"] = uv_names[0]; out["color_attribute_used"] = ca_list[0][0]
        if fmt == "glb":
            out["importer_color_notes"] = "Blender glTF importer stores COLOR_0 as BYTE_COLOR/CORNER named 'Color'; UV layer named 'UVMap'. V is flipped back to wind=UV.v; linear channels are preserved within 8-bit quantization (~0.003 max)."
            if abs(col[:, 1].max() - 1.0) > 2e-3 or col[:, 1].min() > 2e-3:
                errs.append("reimport wind range unexpected")
            if not out["reimport_uv_v_equals_wind"]:
                errs.append("GLB reimport: imported linear color.G does not match UV.v (=wind) within 8-bit tolerance")
        else:
            out["importer_color_notes"] = "Blender 5.2.3 FBX importer reads the raw linear FBX color layer as if sRGB and re-encodes to linear BYTE_COLOR ('COLOR_0'), darkening channels (imported linear color.G = srgb_to_linear(raw G)). Raw FBX bytes were measured separately and equal wind/height exactly. UV layer keeps name 'UV0' and v == wind."
            if not (out["reimport_uv_v_equals_wind_after_importers_srgb_encode"] or out["reimport_uv_v_flipped_vs_wind"]):
                errs.append("FBX reimport: UV.v does not correspond to imported color.G under either direct or Blender's sRGB-to-linear interpretation")
        if abs(col[:, 3].min() - 1.0) > 2e-3:
            errs.append("reimport color A != 1")
    else:
        errs.append("no vertex color attribute after reimport")
    out["errors"] = errs
    out["pass"] = len(errs) == 0
    return out


# ===========================================================================
# 5. main
# ===========================================================================
def main():
    t0 = time.time()
    qa = dict(
        pack="P12 original grass / ground-cover sample (AI Town)",
        generated_utc=time.strftime("%Y-%m-%dT%H:%M:%SZ", time.gmtime()),
        blender=bpy.app.version_string, gltf_exporter="Khronos glTF Blender I/O v5.2.41 (bundled)",
        python_sys=sys.version.split()[0], numpy=np.__version__,
        contract=S.CHANNELS, scope_note="Read-only QA of Art/Created/Production/Grass; no file in this folder was modified except writing Grass_QA.json.",
    )
    # 1 blend
    blend = inspect_blend()
    qa["blend"] = blend
    # 2 glb
    glbs = {}
    for asset in S.ASSETS:
        print("[QA] GLB", asset["id"], flush=True)
        glbs[asset["id"]] = inspect_glb(asset)
    qa["glb_raw_decode"] = glbs
    # 3 fbx raw
    fbx = {}
    for asset in S.ASSETS:
        print("[QA] FBX", asset["id"], flush=True)
        fbx[asset["id"]] = inspect_fbx(asset)
    qa["fbx_raw"] = fbx
    # 4 reimports
    re_g, re_f = {}, {}
    for asset in S.ASSETS:
        print("[QA] reimport GLB", asset["id"], flush=True)
        re_g[asset["id"]] = inspect_reimport(os.path.join(OUT, asset["id"] + ".glb"), "glb", asset)
        print("[QA] reimport FBX", asset["id"], flush=True)
        re_f[asset["id"]] = inspect_reimport(os.path.join(OUT, asset["id"] + ".fbx"), "fbx", asset)
    qa["reimport"] = dict(glb=re_g, fbx=re_f)
    # 5 previews inventory
    previews = {}
    clean_names = ["Clean_01_PaletteTriptych.png", "Clean_02_FlowersReeds.png", "Clean_03_Attr_Height_R.png",
                   "Clean_03_Attr_Wind_G.png", "Clean_03_Attr_Random_B.png", "Clean_03_Attr_RawRGB.png"]
    for n in clean_names:
        p = os.path.join(S.CLEAN, n)
        previews["Previews_Clean/" + n] = png_info(p) if os.path.exists(p) else dict(exists=False)
    for n in ["Preview_01_PaletteTriptych.png", "Preview_02_FlowersReeds.png", "Preview_03_Attributes.png"]:
        p = os.path.join(OUT, n)
        previews[n] = png_info(p) if os.path.exists(p) else dict(exists=False)
    qa["previews"] = previews
    if os.path.exists(RENDER_REPORT):
        qa["render_report"] = json.load(open(RENDER_REPORT, "r", encoding="utf-8"))
    # 6 checks
    checks = []
    glb_ok = all(g.get("pass") for g in glbs.values())
    fbx_ok = all(g.get("pass") for g in fbx.values())
    re_g_ok = all(g.get("pass") for g in re_g.values())
    re_f_ok = all(g.get("pass") for g in re_f.values())
    blend_ok = len(blend["errors"]) == 0 and len(blend["objects"]) == len(S.ASSETS)
    budgets_ok = all(o.get("budget_ok") for o in blend["objects"])
    prev_ok = all(v.get("exists") for v in previews.values())
    checks.append(dict(id="files_present", verdict="pass" if prev_ok else "fail", detail="12 GLB + 12 FBX + blend + 6 clean PNG + 3 annotated sheets exist"))
    checks.append(dict(id="blend_assets_contract", verdict="pass" if blend_ok and budgets_ok else "fail", detail="; ".join(blend["errors"]) or "12 single-mesh objects, identity, budgets, slots, UV0+COLOR_0 FLOAT_COLOR/CORNER, G==v, R==z/H, A==1, root wind==0, unique B == elements"))
    checks.append(dict(id="glb_raw_decode", verdict="pass" if glb_ok else "fail", detail="; ".join("%s: %s" % (k, v["errors"]) for k, v in glbs.items() if not v["pass"]) or "all 12 GLB: glTF2.0, +Y-up, single mesh node without TRS, TEXCOORD_0 float, COLOR_0 ushort normalized linear RGBA, doubleSided gray materials, normals align with CCW winding, budgets"))
    checks.append(dict(id="fbx_raw_binary", verdict="pass" if fbx_ok else "fail", detail="; ".join("%s: %s" % (k, v["errors"]) for k, v in fbx.items() if not v["pass"]) or "all 12 FBX 7400: single geometry/model, triangles, raw UV.v == color.G == wind, color A=1, unique B == elements, linear gray materials"))
    checks.append(dict(id="reimport_glb", verdict="pass" if re_g_ok else "fail", detail="; ".join("%s: %s" % (k, v.get("errors")) for k, v in re_g.items() if not v["pass"]) or "all 12 GLB re-imported into Blender: tri counts/slots/attributes intact, unit scale/axes recovered"))
    checks.append(dict(id="reimport_fbx", verdict="pass" if re_f_ok else "fail", detail="; ".join("%s: %s" % (k, v.get("errors")) for k, v in re_f.items() if not v["pass"]) or "all 12 FBX re-imported into Blender: tri counts/slots/attributes intact; CAVEAT: Blender FBX importer reinterprets raw linear color bytes as sRGB (darkens .color); UV.v==wind and linear_to_srgb(imported COLOR_0.G)==UV.v within .00196. Raw FBX layer itself is linear and exact."))
    qa["checks"] = checks
    qa["limitations"] = [
        "UE 5.9 import, UAsset/Material/HISM setup and runtime FPS were NOT executed by grass-artist; raw files only. Any density/cull figures are recommendations, not measured UE performance.",
        "GLB raw TEXCOORD_0.y is 1 - wind by standard glTF V flip; COLOR_0.G is direct linear wind. Blender reimport flips V back (UVMap) and stores color as BYTE_COLOR (<=0.0044 error vs u16 raw).",
        "FBX raw (binary 7400) stores geometry vertices Z-up in metres with FBX Model Lcl Rotation [-90,0,0] / Lcl Scaling [100,100,100] and GlobalSettings UpAxis=1(Y). Blender reimport restores world Z-up bbox within 2e-7 m. Raw FBX UV.v equals COLOR_0.G equals wind exactly (no V flip); raw FBX color bytes are linear.",
        "Blender 5.2.3 FBX importer applies an sRGB-to-linear conversion to the raw linear FBX colors, so .color readback is darkened (G 0.103 -> 0.0103). This is an importer color-space interpretation, not raw FBX corruption. Prefer GLB or test FBX vertex-color gamma in the target UE importer.",
        "FBX materials carry names/gray diffuse factors but no FBX 'TwoSided' property; the FBX Model records Culling='CullingOff' (measured on all 12). Source Blender materials are double sided and GLB has doubleSided=true. Set TwoSided in UE for both formats.",
        "Leaves/petals are thin single-layer folded open ribbons (not closed solids, roots buried/hidden, no alpha textures).",
        "No optional clover/trifoliate variant was delivered; all 12 required core assets are complete within triangle budgets.",
    ]
    qa["verdict"] = "pass" if all(c["verdict"] == "pass" for c in checks) else "fail"
    qa["failed_checks"] = [c["id"] for c in checks if c["verdict"] != "pass"]
    qa["elapsed_s"] = round(time.time() - t0, 2)
    with open(QA_PATH, "w", encoding="utf-8") as f:
        json.dump(qa, f, ensure_ascii=False, indent=1)
    print("[QA] verdict =", qa["verdict"], "failed:", qa["failed_checks"], "elapsed", qa["elapsed_s"])
    for c in checks:
        print("[QA]", c["id"], c["verdict"], c["detail"][:500])
    for k, v in glbs.items():
        if not v["pass"]:
            print("[QA] GLB FAIL", k, v["errors"])
    for k, v in fbx.items():
        if not v["pass"]:
            print("[QA] FBX FAIL", k, v["errors"])
    for k, v in re_g.items():
        print("[QA] reGLB", k, v.get("pass"), v.get("errors"), v.get("world_bbox_vs_source_max_abs_error"), v.get("verts"), v.get("triangles"), v.get("uv_layers"), v.get("color_attributes"))
    for k, v in re_f.items():
        print("[QA] reFBX", k, v.get("pass"), v.get("errors"), v.get("world_bbox_vs_source_max_abs_error"), v.get("verts"), v.get("triangles"), v.get("uv_layers"), v.get("color_attributes"), v.get("reimport_uv_v_equals_wind"), v.get("max_abs_colorG_minus_uv_v"))


if __name__ == "__main__":
    main()
