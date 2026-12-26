"""Render final preview frames (Eevee, Blender 4.5 LTS) from source/WorkAnimations.blend.

Run: blender -b --factory-startup -P 30_render_previews.py -- --out <Animations dir> [--only VIEWNAME]
Views:
  Planting_pose      6-frame pose sheet frames, seedling prop visible
  Planting_rigonly   same frames/camera, props hidden (pure skeletal proof)
  Fishing_pose       6-frame pose sheet frames, fishing rod prop visible
  Fishing_rigonly    same frames/camera, props hidden
  Fishing_alt        opposite-side 3/4 view with rod (extra QC)
  video_Planting / video_Fishing   all 91 frames 0..90 for the MP4 previews
Raw frames go to <out>/_work/preview_frames/<view>/f###.png; 31_compose_sheets.py
and ffmpeg encode the final PNG sheets / MP4s into <out>/previews/.
"""
import bpy, sys, os, time
HERE = os.path.dirname(os.path.abspath(__file__))
if HERE not in sys.path:
    sys.path.insert(0, HERE)
import render_common as rc

argv = sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else []
def arg(name, default=None):
    return argv[argv.index(name) + 1] if name in argv else default
OUT = arg("--out")
ONLY = arg("--only")
bpy.ops.wm.open_mainfile(filepath=os.path.join(OUT, "source", "WorkAnimations.blend"))
sc = bpy.context.scene
arm = next(o for o in sc.objects if o.type == 'ARMATURE')
for o in sc.objects:
    if o.type == 'MESH':
        keep = o.name in ("Rogue_ArmLeft", "Rogue_ArmRight", "Rogue_Body", "Rogue_Head", "Rogue_LegLeft", "Rogue_LegRight", "Rogue_Cape")
        o.hide_render = not keep
props = rc.PreviewProps(sc, arm)
FR = os.path.join(OUT, "_work", "preview_frames")

PLANT_FRAMES = [0, 15, 30, 45, 60, 75]
FISH_FRAMES = [0, 13, 22, 42, 58, 80]
VIEWS = {
    "Planting_pose": dict(action="Planting", frames=PLANT_FRAMES, props="planting", planting=True,
                          az=15.0, elev=7.0, lens=55.0, target=(0.0, -0.18, 0.88), dist=5.4, res=(660, 560)),
    "Planting_rigonly": dict(action="Planting", frames=PLANT_FRAMES, props="", planting=True,
                             az=15.0, elev=7.0, lens=55.0, target=(0.0, -0.18, 0.88), dist=5.4, res=(660, 560)),
    "Fishing_pose": dict(action="Fishing", frames=FISH_FRAMES, props="fishing", planting=False,
                         az=-30.0, elev=8.0, lens=55.0, target=(0.0, -0.50, 1.28), dist=6.9, res=(744, 600)),
    "Fishing_rigonly": dict(action="Fishing", frames=FISH_FRAMES, props="", planting=False,
                            az=-30.0, elev=8.0, lens=55.0, target=(0.0, -0.50, 1.28), dist=6.9, res=(744, 600)),
    "Fishing_alt": dict(action="Fishing", frames=FISH_FRAMES, props="fishing", planting=False,
                        az=27.0, elev=9.0, lens=55.0, target=(0.0, -0.45, 1.28), dist=6.9, res=(744, 600)),
    "video_Planting": dict(action="Planting", frames=list(range(0, 91)), props="planting", planting=True,
                           az=15.0, elev=7.0, lens=55.0, target=(0.0, -0.18, 0.88), dist=5.4, res=(660, 560)),
    "video_Fishing": dict(action="Fishing", frames=list(range(0, 91)), props="fishing", planting=False,
                          az=-30.0, elev=8.0, lens=55.0, target=(0.0, -0.50, 1.28), dist=6.9, res=(744, 600)),
}

for vname, v in VIEWS.items():
    if ONLY and vname != ONLY:
        continue
    if ONLY is None and len(argv) > 0 and "--sheets-only" in argv and vname.startswith("video_"):
        continue
    outdir = os.path.join(FR, vname)
    os.makedirs(outdir, exist_ok=True)
    act = bpy.data.actions[v["action"]]
    rc.set_action(arm, act)
    rc.setup_studio(sc, az=v["az"], elev=v["elev"], lens=v["lens"], target=v["target"], dist=v["dist"],
                    res=v["res"], samples=32, planting=v["planting"], keep_previous=False)
    props.show(planting=(v["props"] == "planting"), fishing=(v["props"] == "fishing"))
    t_all = time.time()
    for f in v["frames"]:
        sc.frame_set(f)
        bpy.context.view_layer.update()
        if v["props"]:
            props.update(mode=v["props"], t=f / 30.0)
        sc.render.filepath = os.path.join(outdir, f"f{f:03d}.png")
        bpy.ops.render.render(write_still=True)
    print(f"VIEW {vname}: {len(v['frames'])} frames {v['res'][0]}x{v['res'][1]} in {time.time()-t_all:.1f}s -> {outdir}")
print("PREVIEW RENDERS DONE")
