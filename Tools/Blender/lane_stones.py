"""Worn, shallow paving. Eight silhouettes use the Timber limestone tiles."""
from pathlib import Path
import bpy,random,math
out=Path(__file__).resolve().parents[2]/'Saved/Terrain'
bpy.ops.wm.read_factory_settings(use_empty=True)
mat=bpy.data.materials.new('Town limestone')
mat.use_nodes=True
tex=mat.node_tree.nodes.new('ShaderNodeTexImage')
tex.image=bpy.data.images.load(str(out/'Timber/TimberColor.png'))
tex.image.pack()
mat.node_tree.links.new(tex.outputs[0],mat.node_tree.nodes['Principled BSDF'].inputs['Base Color'])
rng=random.Random(920)
r=rng.uniform
for k,tile in enumerate([17,18,19,18,20,19,17,18]):
    pts=[]
    for j,(x,y) in enumerate([(15,-9.5),(15,9.5),(-15,9.5),(-15,-9.5)]):
        a=math.copysign(1,x)
        b=math.copysign(1,y)
        dx=r(1.6,5.6)
        dy=r(1.7,4.8)
        corner=[(x-dx*a,y-b*r(.05,.84)),(x-a*r(.05,.91),y-dy*b)]
        if j%2:corner.reverse()
        pts+=corner
    if k in (1,3,5,6):
        # Notch clipped into the edge, not painted as a dark line.
        pts+= [(-4,-9.39),(-2.1,-7.9),(.5,-9.34)]
    n=len(pts)
    verts=[]
    faces=[]
    colors=[]
    for j,(scale,z) in enumerate([(.95,-2.7),(1,.26),(.94,1.17),(.80,1.53)]):
        for i,(x,y) in enumerate(pts):
            verts.append((x*scale*.01,y*scale*.01,(z+r(-.115,.115))*.01))
            if j:
                a=(j-1)*n+i
                b=(j-1)*n+(i+1)%n
                faces.append([a,b,b+n,a+n])
                colors.append([16,max(17,tile-1),tile][j-1])
    verts.append((r(-.02,.02),r(-.01,.01),.0166))
    for i in range(n):
        faces.append([3*n+i,3*n+(i+1)%n,4*n])
        colors.append(tile)
    name='Flagstone'+str(k)
    mesh=bpy.data.meshes.new(name)
    mesh.from_pydata(verts,[],faces)
    mesh.update()
    layer=mesh.uv_layers.new()
    for poly,c in zip(mesh.polygons,colors):
        for i in poly.loop_indices:
            x,y,_=verts[mesh.loops[i].vertex_index]
            layer.data[i].uv=((c%8+.5+x*2.64)/8,(c//8+.5+y*4.1)/8)
    mesh.materials.append(mat)
    ob=bpy.data.objects.new(name,mesh)
    bpy.context.collection.objects.link(ob)
    bpy.ops.object.select_all(action='DESELECT')
    ob.select_set(True)
    bpy.context.view_layer.objects.active=ob
    bpy.ops.export_scene.gltf(filepath=str(out/(name+'.glb')),export_format='GLB',use_selection=True,
        export_yup=True,export_materials='NONE',export_texcoords=True,export_normals=True)
    ob.location=(k%4*.35,k//4*.26,0)
bpy.ops.wm.save_as_mainfile(filepath=str(out/'Flagstones.blend'))
