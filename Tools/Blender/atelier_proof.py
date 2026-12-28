"""Orthographic contact sheet of actual Blender meshes. Individual groups scaled to fit."""
import bpy, math
from pathlib import Path
from mathutils import Vector
root=Path(__file__).resolve().parents[2]
out=root/'Saved/Terrain/Atelier'
bpy.ops.wm.open_mainfile(filepath=str(out/'Atelier.blend'))
sc=bpy.context.scene
lib={o.name:o for o in sc.objects}
for o in lib.values(): o.hide_render=True
def put(name,x,y,s,rot=0):
    ob=lib[name].copy()
    sc.collection.objects.link(ob)
    ob.hide_render=False
    ob.location=(x,y,.016)
    ob.rotation_euler.z=rot
    ob.scale=(s,)*3
for x in [-1.4,0,1.4]:
    for y in [-1.13,1.13]:
        bpy.ops.mesh.primitive_cylinder_add(vertices=80,radius=.625,depth=.045,location=(x,y,-.016))
        disk=bpy.context.object
        mat=bpy.data.materials.new('Backing')
        mat.diffuse_color=(.225,.268,.091,1) if y>0 else (.49,.34,.201,1)
        mat.use_nodes=True
        mat.node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value=mat.diffuse_color
        disk.data.materials.append(mat)
        bevel=disk.modifiers.new('Round','BEVEL')
        bevel.width=.014
        bevel.segments=3
put('Petals0',-1.55,1.08,6.2,.48)
put('Petals1',-1.16,1.06,4.5,-.48)
put('Herb2',-1.36,.85,3.9)
put('Herb1',-1.52,1.31,5.2)
put('Fir0',-.19,1.2,1.)
put('Fir2',.26,1.2,.72)
put('Fir1',.13,.86,.48)
put('Crag0',1.55,1.19,3.52,.29)
put('Crag1',1.11,1.04,2.04,-.9)
put('Crag2',1.51,.86,1.35)
put('Herb2',1.28,.85,1.87)
put('Produce',-1.4,-1.13,3.5,-.18)
put('Sheaf',0,-1.13,2.27)
put('Anvil',1.44,-1.13,2.41,.28)
bpy.ops.mesh.primitive_plane_add(size=200,location=(0,0,-.04))
mat=bpy.data.materials.new('Backdrop')
mat.diffuse_color=(.79,.71,.54,1)
mat.use_nodes=True
mat.node_tree.nodes.get('Principled BSDF').inputs['Base Color'].default_value=mat.diffuse_color
bpy.context.object.data.materials.append(mat)
bpy.ops.object.camera_add(location=(0,-7,4.38))
cam=bpy.context.object
cam.rotation_euler=(Vector((0,0,.31))-cam.location).to_track_quat('-Z','Y').to_euler()
cam.data.type='ORTHO'
cam.data.ortho_scale=4.25
sc.camera=cam
sc.world=bpy.data.worlds.new('Bounce')
sc.world.color=(.72,.79,.96)
bpy.ops.object.light_add(type='SUN',location=(-3,-3,5))
sun=bpy.context.object
sun.rotation_euler=Vector((-.9,-.7,1.45)).to_track_quat('Z','Y').to_euler()
sun.data.energy=3.15
sun.data.color=(1,.865,.655)
sun.data.angle=.16
sc.render.engine='CYCLES'
sc.cycles.samples=8
sc.cycles.use_denoising=True
sc.cycles.max_bounces=3
sc.render.resolution_percentage=100
sc.render.resolution_x=1536
sc.render.resolution_y=992
sc.render.filepath=str(out/'AtelierProof.png')
sc.view_settings.view_transform='AgX'
sc.view_settings.look='AgX - Medium High Contrast'
bpy.ops.render.render(write_still=True)
