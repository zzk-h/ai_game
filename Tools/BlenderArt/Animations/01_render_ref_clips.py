"""Render reference frames of stock KayKit Rogue actions for selection/evidence.
Usage:
  blender -b --factory-startup -P 01_render_ref_clips.py -- --src Rogue.glb --outdir DIR --actions "Interact,Use_Item" [--frames 0,0.25,0.5,0.75] [--res 360x420] [--samples 16] [--hide-weapons 1]
Outputs <outdir>/<action>__f<frame>.png and prints timings. Does not modify the source GLB.
"""
import bpy, sys, os, time, math
from mathutils import Vector

def arg(name, default=None):
    a = sys.argv
    if name in a:
        return a[a.index(name) + 1]
    return default

src = arg("--src")
outdir = arg("--outdir")
actions = arg("--actions", "Idle").split(",")
fracs = [float(x) for x in arg("--frames", "0,0.2,0.4,0.6,0.8,0.97").split(",")]
res = arg("--res", "360x420").split("x")
RES_X, RES_Y = int(res[0]), int(res[1])
samples = int(arg("--samples", "16"))
hide_weapons = arg("--hide-weapons", "1") == "1"
az = float(arg("--az", "28"))       # camera azimuth around Z (0 = straight in front, + = model's left side)
elev = float(arg("--elev", "9"))
outprefix = arg("--prefix", "")
os.makedirs(outdir, exist_ok=True)

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=src)
sc = bpy.context.scene
arm = next(o for o in sc.objects if o.type == 'ARMATURE')
print("IMPORTED objects:", [(o.name, o.type, o.hide_render) for o in sc.objects])
for m in bpy.data.materials:
    print("MAT", m.name, "use_nodes", m.use_nodes, "blend", getattr(m, "blend_method", None))
    if m.use_nodes:
        for n in m.node_tree.nodes:
            if n.type == 'TEX_IMAGE':
                print("   IMG", n.image.name if n.image else None, n.image.size[:] if n.image else None)

# hide helper / weapons
weapon_names = {"Knife_Offhand", "1H_Crossbow", "2H_Crossbow", "Knife", "Throwable"}
for o in sc.objects:
    if o.type == 'MESH':
        if o.name == 'Icosphere' or (hide_weapons and o.name in weapon_names):
            o.hide_render = True

# ---------- studio ----------
def mat_simple(name, rgba, rough=0.8):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    bsdf = m.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Base Color"].default_value = rgba
    bsdf.inputs["Roughness"].default_value = rough
    return m

# backdrop ground plane (large, matte)
bpy.ops.mesh.primitive_plane_add(size=40, location=(0, 0, 0))
ground = bpy.context.object
ground.name = "STUDIO_ground"
ground.data.materials.append(mat_simple("STUDIO_ground_mat", (0.11, 0.135, 0.155, 1.0), 0.92))

# subtle fake horizon backdrop: vertical curved wall omitted; world gradient via world color
world = bpy.data.worlds.new("STUDIO_world")
world.use_nodes = True
bg = world.node_tree.nodes.get("Background")
bg.inputs[0].default_value = (0.035, 0.05, 0.07, 1.0)
bg.inputs[1].default_value = 0.8
sc.world = world

def add_area(name, loc, energy, color, size):
    ld = bpy.data.lights.new(name, 'AREA')
    ld.energy = energy
    ld.color = color
    ld.size = size
    ob = bpy.data.objects.new(name, ld)
    sc.collection.objects.link(ob)
    ob.location = loc
    ob.rotation_euler = (Vector((0, 0, 1.05)) - Vector(loc)).to_track_quat('-Z', 'Y').to_euler()
    return ob

add_area("STUDIO_key", (2.6, -3.6, 4.2), 620, (1.0, 0.93, 0.84), 3.0)
add_area("STUDIO_fill", (-3.2, -2.3, 2.0), 260, (0.72, 0.84, 1.0), 3.0)
add_area("STUDIO_rim", (-1.4, 2.8, 3.4), 420, (1.0, 0.82, 0.62), 2.0)

# camera
cam_data = bpy.data.cameras.new("STUDIO_cam")
cam_data.lens = 58
cam = bpy.data.objects.new("STUDIO_cam", cam_data)
sc.collection.objects.link(cam)
sc.camera = cam
az_r, el_r = math.radians(az), math.radians(elev)
target = Vector((0.0, -0.02, 1.08))
dist = 6.2
cam.location = target + Vector((math.sin(az_r) * math.cos(el_r) * dist, -math.cos(az_r) * math.cos(el_r) * dist, math.sin(el_r) * dist))
cam.rotation_euler = (target - cam.location).to_track_quat('-Z', 'Y').to_euler()

sc.render.engine = 'BLENDER_EEVEE_NEXT'
try:
    sc.eevee.taa_render_samples = samples
except Exception as e:
    print("eevee samples set err", e)
sc.render.resolution_x = RES_X
sc.render.resolution_y = RES_Y
sc.render.resolution_percentage = 100
sc.render.image_settings.file_format = 'PNG'
sc.render.image_settings.color_mode = 'RGB'
sc.render.film_transparent = False
try:
    sc.view_settings.view_transform = 'AgX'
    sc.view_settings.look = 'AgX - Medium High Contrast'
except Exception as e:
    print("color mgmt fallback", e)
print("ENGINE", sc.render.engine, "RES", RES_X, RES_Y)

ad = arm.animation_data
if ad is None:
    ad = arm.animation_data_create()
for tr in ad.nla_tracks:
    tr.mute = True

def set_action(act):
    ad.action = act
    if hasattr(ad, "action_slot"):
        try:
            slots = list(act.slots)
            if slots:
                ad.action_slot = slots[0]
        except Exception as e:
            print("slot err", e)

start_all = time.time()
for an in actions:
    an = an.strip()
    act = bpy.data.actions.get(an)
    if act is None:
        print("MISSING ACTION", an)
        continue
    set_action(act)
    f0, f1 = act.frame_range
    for fr in fracs:
        f = int(round(f0 + (f1 - f0) * fr))
        sc.frame_set(f)
        bpy.context.view_layer.update()
        path = os.path.join(outdir, f"{outprefix}{an}__f{f:03d}.png")
        sc.render.filepath = path
        t0 = time.time()
        bpy.ops.render.render(write_still=True)
        print(f"RENDERED {an} frame={f} range=({f0:.2f},{f1:.2f}) frac={fr} t={time.time()-t0:.2f}s -> {path}")
print("TOTAL", round(time.time() - start_all, 2), "s")
