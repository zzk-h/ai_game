"""Render a close view of the same street props that are shipped to UE."""
from pathlib import Path
import bpy, math
from mathutils import Vector
out=Path(__file__).resolve().parents[2]/'Saved/Terrain/Timber'
bpy.ops.wm.open_mainfile(filepath=str(out/'Timber.blend'))
sc=bpy.context.scene
for ob in sc.objects: ob.hide_render=True
def put(name,x,y,z,s,angle):
    ob=sc.objects[name].copy()
    sc.collection.objects.link(ob)
    ob.hide_render=False
    ob.location=(x,y,z)
    ob.scale=(s,)*3
    ob.rotation_euler.z=math.radians(angle)
put('PineCrate',-.39,0,0,1,15)
put('AppleTray',-.39,0,.25,1,-1)
put('PineCrate',.01,.02,0,.92,-14)
put('LinenTray',.01,.02,.23,.98,-4)
put('OakCask',.35,0,0,1.04,18)
put('MarketPennant',.48,.095,0,1,14)
bpy.ops.mesh.primitive_plane_add(size=50,location=(0,0,-.001))
mat=bpy.data.materials.new('Linen')
mat.diffuse_color=(.52,.49,.35,1)
bpy.context.object.data.materials.append(mat)
bpy.ops.object.camera_add(location=(0,-6,3.68))
cam=bpy.context.object
cam.rotation_euler=(Vector((0,0,.195))-cam.location).to_track_quat('-Z','Y').to_euler()
cam.data.type='ORTHO'
cam.data.ortho_scale=1.41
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
sc.cycles.samples=9
sc.cycles.use_denoising=True
sc.cycles.max_bounces=3
sc.render.resolution_percentage=100
sc.render.resolution_x=1280
sc.render.resolution_y=602
sc.render.filepath=str(out/'GoodsProof.png')
sc.view_settings.view_transform='AgX'
sc.view_settings.look='AgX - Medium High Contrast'
bpy.ops.render.render(write_still=True)
