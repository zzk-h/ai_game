"""Inspect the KayKit Rogue.glb rig/actions in Blender (headless).
Usage: blender -b --factory-startup -P 00_inspect_rig.py -- <Rogue.glb> <out_json>
Writes nothing to the game project except the requested JSON.
"""
import bpy, sys, json, os
from mathutils import Vector

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
src = argv[0]
out = argv[1]

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
sc = bpy.context.scene
info = {"source": src, "fps": sc.render.fps, "objects": [], "actions": [], "bones": [], "armature": None}

for o in bpy.context.scene.objects:
    d = {"name": o.name, "type": o.type, "parent": o.parent.name if o.parent else None,
         "parent_type": o.parent_type, "parent_bone": o.parent_bone,
         "location": list(o.location), "rotation_mode": o.rotation_mode,
         "scale": list(o.scale)}
    if o.type == 'MESH':
        d["verts"] = len(o.data.vertices)
        d["polys"] = len(o.data.polygons)
        d["materials"] = [m.name if m else None for m in o.data.materials]
        d["modifiers"] = [(m.name, m.type) for m in o.modifiers]
        d["vgroups"] = len(o.vertex_groups)
        # world-space bounds at rest
        wb = [o.matrix_world @ Vector(c) for c in o.bound_box]
        d["bbox_world_min"] = [round(min(v[i] for v in wb), 4) for i in range(3)]
        d["bbox_world_max"] = [round(max(v[i] for v in wb), 4) for i in range(3)]
    if o.type == 'ARMATURE':
        info["armature"] = o.name
        d["matrix_world"] = [list(r) for r in o.matrix_world]
        for b in o.data.bones:
            info["bones"].append({
                "name": b.name, "parent": b.parent.name if b.parent else None,
                "use_deform": b.use_deform,
                "head_local": [round(x, 5) for x in b.head_local],
                "tail_local": [round(x, 5) for x in b.tail_local],
            })
    info["objects"].append(d)

for a in bpy.data.actions:
    fr = list(a.frame_range)
    d = {"name": a.name, "frame_range": fr, "use_fake_user": a.use_fake_user}
    try:
        d["fcurves_legacy"] = len(a.fcurves)
    except Exception as e:
        d["fcurves_legacy"] = "err:" + str(e)[:40]
    try:
        bags = []
        for layer in a.layers:
            for strip in layer.strips:
                for cb in strip.channelbags:
                    bags.append(len(cb.fcurves))
        d["channelbags"] = bags
    except Exception as e:
        d["channelbags"] = "err:" + str(e)[:40]
    info["actions"].append(d)

print("INSPECT fps", sc.render.fps, "objects", len(info["objects"]), "actions", len(info["actions"]))
for d in info["objects"]:
    print("OBJ", d["type"], d["name"], "parent", d["parent"], d.get("verts"), d.get("bbox_world_min"), d.get("bbox_world_max"))
print("BONES", len(info["bones"]))
for b in info["bones"]:
    print("  BONE", b["name"], "<-", b["parent"], "head", b["head_local"], "tail", b["tail_local"])
for d in info["actions"]:
    print("ACTION", d["name"], d["frame_range"], d["fcurves_legacy"])

with open(out, "w", encoding="utf-8") as f:
    json.dump(info, f, ensure_ascii=False, indent=1)
print("WROTE", out)
