"""Export authored actions to raw GLB (canonical KayKit bone names) and raw FBX
(animation-only, UE Interchange-safe underscore bone names), save the master
.blend, and record reference poses for the independent round-trip verifier.

Called by 10_build_animations.py: run_exports(sc, arm, rig, actP, actF, OUT, SRC).
"""
import bpy, os, json, time, hashlib
from mathutils import Vector

CHAR_MESHES = ["Rogue_ArmLeft", "Rogue_ArmRight", "Rogue_Body", "Rogue_Head", "Rogue_LegLeft", "Rogue_LegRight", "Rogue_Cape"]
REF_FRAMES = {
    "Planting": [0, 8, 15, 23, 30, 45, 60, 74, 75, 90],
    "Fishing": [0, 10, 13, 18, 21, 22, 23, 30, 44, 59, 66, 75, 90],
}
KEY_BONES = ["root", "hips", "spine", "chest", "head", "upperarm.l", "lowerarm.l", "wrist.l", "hand.l",
             "upperarm.r", "lowerarm.r", "wrist.r", "hand.r", "upperleg.l", "lowerleg.l", "foot.l", "toes.l",
             "upperleg.r", "lowerleg.r", "foot.r", "toes.r"]


def _set_action(arm, act):
    ad = arm.animation_data or arm.animation_data_create()
    ad.action = act
    try:
        if hasattr(ad, 'action_slot') and act.slots:
            ad.action_slot = act.slots[0]
    except Exception as e:
        print("set_action slot note", e)


def _deselect_all():
    for o in bpy.context.view_layer.objects:
        o.select_set(False)


def _md5(path):
    h = hashlib.md5()
    with open(path, 'rb') as f:
        for b in iter(lambda: f.read(1 << 20), b''):
            h.update(b)
    return h.hexdigest()


def _fix_glb_animation_name(path, new_name):
    """Blender 4.5 ACTIVE_ACTIONS export names the single glTF animation generically
    ('Animation'); rewrite only that JSON name (payload/BIN untouched) so the
    imported asset is self-describing (Planting / Fishing)."""
    import struct
    with open(path, 'rb') as fh:
        data = fh.read()
    magic, ver, total = struct.unpack_from('<4sII', data, 0)
    assert magic == b'glTF' and ver == 2
    chunks = []
    off = 12
    while off < total:
        clen, ctype = struct.unpack_from('<II', data, off)
        chunks.append((ctype, data[off + 8:off + 8 + clen]))
        off += 8 + clen
    j = json.loads(chunks[0][1].decode('utf-8'))
    assert len(j.get('animations', [])) == 1, "expected exactly one animation in per-action GLB"
    old = j['animations'][0].get('name')
    j['animations'][0]['name'] = new_name
    js = json.dumps(j, ensure_ascii=False, separators=(',', ':')).encode('utf-8')
    pad = (-len(js)) % 4
    js += b' ' * pad
    chunks[0] = (chunks[0][0], js)
    out = bytearray(struct.pack('<4sII', b'glTF', 2, 0))
    for ctype, cdata in chunks:
        out += struct.pack('<II', len(cdata), ctype) + cdata
    struct.pack_into('<I', out, 8, len(out))
    with open(path, 'wb') as fh:
        fh.write(out)
    return old


def run_exports(sc, arm, rig, actP, actF, OUT, SRC):
    raw = os.path.join(OUT, "raw")
    source = os.path.join(OUT, "source")
    val = os.path.join(OUT, "validation")
    os.makedirs(raw, exist_ok=True); os.makedirs(source, exist_ok=True); os.makedirs(val, exist_ok=True)
    actions = {"Planting": actP, "Fishing": actF}
    log = {"blender": bpy.app.version_string, "exports": {}}

    # ---------- master .blend (canonical dotted bone names, both actions) ----------
    for o in sc.objects:
        if o.type == 'MESH':
            keep = o.name in CHAR_MESHES
            o.hide_render = not keep
            try:
                o.hide_set(not keep)
            except Exception:
                pass
    arm.hide_render = False
    try:
        arm.hide_set(False)
    except Exception:
        pass
    for an, act in actions.items():
        act.use_fake_user = True
    sc.render.fps = 30
    sc.render.fps_base = 1.0
    sc.frame_start = 0
    sc.frame_end = 90
    sc.frame_set(0)
    _set_action(arm, actP)
    txt = bpy.data.texts.get("README_WorkAnimations") or bpy.data.texts.new("README_WorkAnimations")
    txt.clear()
    txt.write(
        "AI Town - original player work animations (KayKit Rogue rig)\n"
        "Actions: Planting (frames 0-90 @30fps, loop, 3.000 s), Fishing (frames 0-90 @30fps, loop, 3.000 s).\n"
        "Only pose-bone rotations (all 41 bones) and hips translation are keyed; root is static.\n"
        "Preview props (fishing rod, rice seedling bundle) are render-time helpers in Tools/BlenderArt/Animations/render_common.py\n"
        "and are NOT part of the master .blend, the FBX files or the GLB files.\n"
        "Rest pose is the KayKit T-pose. +X = character LEFT, -Y = FORWARD, +Z = UP in Blender.\n"
        "Raw FBX exports use underscore bone names (upperarm_l, IK-foot_l ...) to match the existing UE\n"
        "TownFarmer/TownTraveler skeletons; GLB exports keep the original KayKit dotted names.\n"
        "Regenerate: see manifest.md / Tools/BlenderArt/Animations.\n")
    blend_path = os.path.join(source, "WorkAnimations.blend")
    bpy.ops.wm.save_as_mainfile(filepath=blend_path, compress=True)
    log["exports"]["blend"] = {"path": blend_path, "bytes": os.path.getsize(blend_path), "md5": _md5(blend_path)}
    print("SAVED MASTER BLEND", blend_path, os.path.getsize(blend_path))

    # ---------- reference poses for round-trip verification ----------
    ref = {"frames": {}, "fps": 30}
    for an, act in actions.items():
        _set_action(arm, act)
        ref["frames"][an] = {}
        for f in REF_FRAMES[an]:
            sc.frame_set(f)
            bpy.context.view_layer.update()
            ref["frames"][an][str(f)] = {bn: [round(v, 6) for v in arm.pose.bones[bn].head] for bn in KEY_BONES}
        # also record object-level transform (must stay identity)
        ref.setdefault("object_matrix_world", {})[an] = [list(r) for r in arm.matrix_world]
    with open(os.path.join(val, "reference_poses.json"), "w", encoding="utf-8") as fh:
        json.dump(ref, fh, indent=1)

    # ---------- GLB (canonical names, skinned character + single active action) ----------
    gltf_paths = {}
    for an, act in actions.items():
        sc.frame_set(0)
        _set_action(arm, act)
        _deselect_all()
        arm.select_set(True)
        for mn in CHAR_MESHES:
            o = bpy.data.objects.get(mn)
            if o is not None:
                o.hide_set(False)
                o.select_set(True)
        bpy.context.view_layer.objects.active = arm
        path = os.path.join(raw, an + ".glb")
        bpy.ops.export_scene.gltf(
            filepath=path, export_format='GLB', use_selection=True, check_existing=False,
            export_apply=False, export_animations=True, export_animation_mode='ACTIVE_ACTIONS',
            export_frame_range=True, export_frame_step=1, export_force_sampling=True,
            export_nla_strips=False, export_optimize_animation_size=False,
            export_optimize_animation_keep_anim_armature=True,
            export_anim_slide_to_zero=True, export_bake_animation=False,
            export_reset_pose_bones=True, export_skins=True, export_all_influences=False,
            export_morph=False, export_yup=True, export_cameras=False, export_lights=False,
            export_materials='EXPORT', export_image_format='AUTO', export_extras=False)
        old_anim_name = _fix_glb_animation_name(path, an)
        gltf_paths[an] = path
        log["exports"][an + ".glb"] = {"path": path, "bytes": os.path.getsize(path), "md5": _md5(path),
                                       "animation_name": an, "blender_default_anim_name": old_anim_name}
        print("EXPORTED GLB", path, os.path.getsize(path), "anim renamed", old_anim_name, "->", an)

    # ---------- FBX (animation-only, underscore bone names for existing UE skeletons) ----------
    rename_map = {}
    for b in arm.data.bones:
        if '.' in b.name:
            new = b.name.replace('.', '_')
            rename_map[b.name] = new
            b.name = new
    print("RENAMED BONES", len(rename_map))
    log["fbx_bone_rename_examples"] = dict(list(rename_map.items())[:8])
    # Blender only auto-rewrites fcurve paths of the *active* action on bone rename.
    # Explicitly rewrite every action's pose.bones["old.name"] data paths so both
    # exported takes really animate the dotted arm/leg/foot bones.
    rewritten = 0
    for an, act in actions.items():
        for layer in act.layers:
            for strip in layer.strips:
                for cb in strip.channelbags:
                    for fc in cb.fcurves:
                        dp = fc.data_path
                        if dp.startswith('pose.bones["'):
                            old = dp.split('"')[1]
                            new = old.replace('.', '_')
                            if old != new:
                                fc.data_path = dp.replace('pose.bones["%s"]' % old, 'pose.bones["%s"]' % new, 1)
                                rewritten += 1
        try:
            act.update_tag()
        except Exception:
            pass
    log["fbx_fcurve_paths_rewritten"] = rewritten
    print("REWROTE FCURVE PATHS", rewritten)
    for an, act in actions.items():
        _set_action(arm, act)
        sc.frame_set(0)
        sc.name = an   # Blender's FBX single-take export names the take from the scene
        _deselect_all()
        arm.select_set(True)
        bpy.context.view_layer.objects.active = arm
        path = os.path.join(raw, an + ".fbx")
        bpy.ops.export_scene.fbx(
            filepath=path, check_existing=False, use_selection=True, object_types={'ARMATURE'},
            global_scale=1.0, apply_unit_scale=True, apply_scale_options='FBX_SCALE_ALL',
            use_space_transform=True, axis_forward='-Z', axis_up='Y',
            bake_anim=True, bake_anim_use_all_bones=True, bake_anim_use_nla_strips=False,
            bake_anim_use_all_actions=False, bake_anim_force_startend_keying=True,
            bake_anim_step=1.0, bake_anim_simplify_factor=0.0,
            add_leaf_bones=False, primary_bone_axis='Y', secondary_bone_axis='X',
            armature_nodetype='NULL', path_mode='AUTO', embed_textures=False)
        log["exports"][an + ".fbx"] = {"path": path, "bytes": os.path.getsize(path), "md5": _md5(path)}
        print("EXPORTED FBX", path, os.path.getsize(path))
    with open(os.path.join(val, "export_log.json"), "w", encoding="utf-8") as fh:
        json.dump(log, fh, indent=1)
    print("EXPORTS DONE")
    return log
