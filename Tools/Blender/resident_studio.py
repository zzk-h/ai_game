"""Open the production GLBs in Blender and inspect the actual idle skin."""
import bpy,math,sys
from mathutils import Vector
from pathlib import Path
root=Path(__file__).resolve().parents[2]
assets=root/'Design/TownPlan/Characters/Models'
out=root/'Saved/Terrain'
bpy.ops.wm.read_factory_settings(use_empty=True)
scene=bpy.context.scene
scene.world=bpy.data.worlds.new('Porcelain')
scene.world.color=(.61,.64,.72)
scene.render.engine='CYCLES'
scene.cycles.samples=6
scene.cycles.use_denoising=True
scene.cycles.max_bounces=3
scene.render.resolution_percentage=100
scene.render.resolution_x=1750
scene.render.resolution_y=592
scene.view_settings.view_transform='AgX'
scene.view_settings.look='AgX - Medium High Contrast'
scene.render.use_file_extension=True
scene.render.image_settings.file_format='PNG'
bpy.ops.object.camera_add(location=(0,-14,3.4))
cam=scene.camera=bpy.context.object
cam.rotation_euler=(Vector((0,0,1.1))-cam.location).to_track_quat('-Z','Y').to_euler()
cam.data.type='ORTHO'
cam.data.ortho_scale=7.95
bpy.ops.mesh.primitive_plane_add(size=200)
ground=bpy.context.object
ground.name='Warm paper'
m=bpy.data.materials.new('Paper')
m.diffuse_color=(.74,.57,.36,1)
ground.data.materials.append(m)
for p,energy,size,col in [((-3,-5,7),800,4,(1,.83,.64)),((3,2,5),850,3,(1,.85,.58)),((1,-6,3),300,5,(.8,.9,1))]:
    bpy.ops.object.light_add(type='AREA',location=p)
    lamp=bpy.context.object
    lamp.rotation_euler=(-lamp.location).to_track_quat('-Z','Y').to_euler()
    lamp.data.energy=energy
    lamp.data.shape='DISK'
    lamp.data.size=size
    lamp.data.color=col
roots=[]
for i,name in enumerate(['Farmer','Fisher','Merchant','Officer','Bandit']):
    old=set(scene.objects)
    bpy.ops.import_scene.gltf(filepath=str(assets/('Villager'+name+'.glb')))
    objs=set(scene.objects)-old
    group=bpy.data.objects.new(name,None)
    scene.collection.objects.link(group)
    for ob in objs:
        if ob.type=='MESH' and len(ob.data.vertices)<500:ob.hide_render=ob.hide_viewport=True
        if not ob.parent:ob.parent=group
    roots.append(group)
    group.location.x=1.54*(i-2)
scene.frame_set(1)
scene.frame_end=60
bpy.ops.file.pack_all()
bpy.context.preferences.filepaths.save_version=0
bpy.ops.wm.save_as_mainfile(filepath=str(assets/'Residents.blend'))
for tag,angle in [('Front',0),('Quarter',38),('Back',163)]:
    for group in roots:group.rotation_euler.z=math.radians(angle)
    scene.render.filepath=str(out/('Cast'+tag+'.png'))
    bpy.ops.render.render(write_still=True)
