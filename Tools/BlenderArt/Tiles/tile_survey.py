# Read-only survey renders of the raw KayKit tiles used by v3: roads A/B/E/F/H/M/K, hex_water, building_grain.
# Only for visual inspection before rework; raw files unchanged.
import bpy, os, math, json
from mathutils import Vector
ROOT = r"D:\ai_game"; OUT = os.path.join(ROOT, "Saved", "Review", "TileRework", "_Survey"); os.makedirs(OUT, exist_ok=True)
T = os.path.join(ROOT, "Art", "KayKit", "MedievalHexagon", "addons", "kaykit_medieval_hexagon_pack", "Assets", "gltf")
ITEMS = [(n, os.path.join(T, "tiles", "roads", n + ".gltf")) for n in ["hex_road_A","hex_road_B","hex_road_E","hex_road_F","hex_road_H","hex_road_M","hex_road_K"]] + [("hex_water", os.path.join(T,"tiles","base","hex_water.gltf")), ("building_grain", os.path.join(T,"buildings","neutral","building_grain.gltf"))]
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene; sc.unit_settings.system='METRIC'
# studio
bpy.ops.mesh.primitive_plane_add(size=30, location=(0,0,-1.05)); gp = bpy.context.object; gp.name="SurveyGround"
gm = bpy.data.materials.new("SurveyGroundMat"); gm.use_nodes=True; gm.node_tree.nodes["Principled BSDF"].inputs["Base Color"].default_value=(0.36,0.40,0.34,1); gm.node_tree.nodes["Principled BSDF"].inputs["Roughness"].default_value=.9; gp.data.materials.append(gm)
w=bpy.data.worlds.new("SurveyWorld"); sc.world=w; w.use_nodes=True; w.node_tree.nodes["Background"].inputs[0].default_value=(.55,.60,.58,1); w.node_tree.nodes["Background"].inputs[1].default_value=.38
for loc,en,col,sz in [((-2.3,-3.0,3.4),300,(1,.92,.8),3.2),((3,-1.8,2),100,(.8,.88,1),3.6),((1.2,3.2,2.6),160,(1,.9,.74),2.6)]:
    bpy.ops.object.light_add(type='AREA', location=loc); l=bpy.context.object; l.data.energy=en; l.data.color=col; l.data.size=sz; l.rotation_euler=(Vector((0,0,.1))-l.location).to_track_quat('-Z','Y').to_euler()
bpy.ops.object.camera_add(location=(0,-3,2.6)); cam=bpy.context.object; sc.camera=cam; sc.render.engine='BLENDER_EEVEE'; sc.render.resolution_percentage=100; sc.view_settings.view_transform='Standard'; sc.view_settings.look='None'; sc.view_settings.exposure=-0.55
sc.render.image_settings.file_format='PNG'
def shot(name, loc, look, ortho, res):
    sc.render.resolution_x, sc.render.resolution_y = res; cam.location=loc; cam.rotation_euler=(Vector(look)-Vector(loc)).to_track_quat('-Z','Y').to_euler(); cam.data.type='ORTHO'; cam.data.ortho_scale=ortho; sc.render.filepath=os.path.join(OUT,name); bpy.ops.render.render(write_still=True)
meta={}
for name,path in ITEMS:
    for o in list(bpy.data.objects):
        if o not in (gp,cam) and o.type in ('MESH','EMPTY'): bpy.data.objects.remove(o, do_unlink=True)
    before=set(bpy.data.objects); bpy.ops.import_scene.gltf(filepath=path); new=[o for o in bpy.data.objects if o not in before]
    info={"objects":[o.name for o in new],"meshes":[]}
    for o in new:
        if o.type=='MESH':
            pts=[o.matrix_world@Vector(c) for c in o.bound_box]; info["meshes"].append({"name":o.name,"min":[round(min(p[i] for p in pts),3) for i in range(3)],"max":[round(max(p[i] for p in pts),3) for i in range(3)]})
    meta[name]=info
    shot(name+"_top.png",(0,-0.001,5),(0,0,0),2.75,(700,700))
    shot(name+"_3q.png",(-1.45,-3.05,2.55),(0,0,0.02),2.85,(700,560))
    print("SURVEY",name,info)
json.dump(meta,open(os.path.join(OUT,"survey_meta.json"),"w",encoding="utf-8"),indent=1)
print("SURVEY_DONE")

