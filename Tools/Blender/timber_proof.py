"""Render the exported mesh groups in Blender, scaled to compare detailing."""
from pathlib import Path
import bpy, math
from mathutils import Vector
out=Path(__file__).resolve().parents[2]/'Saved/Terrain/Timber'
bpy.ops.wm.open_mainfile(filepath=str(out/'Timber.blend'))
sc=bpy.context.scene
for ob in sc.objects: ob.hide_render=True
for names,x,y,s,angle in [
    (('Cottage','CottageGarden'),-1.10,2.13,1.33,.48),
    (('BalconyHouse','BalconyFlowers'),1.10,2.06,1.05,.46),
    (('Grocer','GrocerGoods'),-1.18,-1.90,.81,.34),
    (('WatchHouse','WatchInsignia'),1.10,-2.1,1.15,-.48)]:
    for name in names:
        o=sc.objects[name]
        o.hide_render=False
        o.location=(x,y,0)
        o.rotation_euler.z=angle
        o.scale=(s,s,s)
bpy.ops.mesh.primitive_plane_add(size=50,location=(0,0,-.001))
mat=bpy.data.materials.new('Warm linen')
mat.diffuse_color=(.52,.49,.35,1)
bpy.context.object.data.materials.append(mat)
bpy.ops.object.camera_add(location=(0,-7,3.93))
cam=bpy.context.object
cam.rotation_euler=(Vector((0,0,.54))-cam.location).to_track_quat('-Z','Y').to_euler()
cam.data.type='ORTHO'
cam.data.ortho_scale=4.45
sc.camera=cam
sc.world=bpy.data.worlds.new('Bounce')
sc.world.color=(.69,.78,.98)
bpy.ops.object.light_add(type='SUN',location=(-3,-3,5))
sun=bpy.context.object
sun.rotation_euler=Vector((-.94,-1.25,1.54)).to_track_quat('Z','Y').to_euler()
sun.data.energy=3.35
sun.data.color=(1,.855,.67)
sun.data.angle=.19
sc.render.engine='CYCLES'
sc.cycles.samples=8
sc.cycles.use_denoising=True
sc.cycles.max_bounces=3
sc.render.resolution_percentage=100
sc.render.resolution_x=1552
sc.render.resolution_y=1352
sc.render.filepath=str(out/'TimberProof.png')
sc.view_settings.view_transform='AgX'
sc.view_settings.look='AgX - Medium High Contrast'
bpy.ops.render.render(write_still=True)
