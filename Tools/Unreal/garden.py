"""Stage 3: replace displays while retaining the exact original navigation actors."""
from pathlib import Path
import unreal as u
import json, math, random
from collections import defaultdict, Counter

atelier = globals().get('ATELIER',False)
version = 'Atelier' if atelier else 'Garden'
root = Path(u.Paths.convert_relative_path_to_full(u.Paths.project_saved_dir()))/'Terrain'/version
art = '/Game/AITown/Art/'+version
base = '/Game/AITown/Maps/Sunlit_L_ToyTown_Meadow_v4'
target = '/Game/AITown/Maps/'+version+'_L_ToyTown_Meadow_v4'
lib = u.EditorAssetLibrary
tools = u.AssetToolsHelpers.get_asset_tools()
mel = u.MaterialEditingLibrary
editor = u.EditorLoadingAndSavingUtils
eas = u.get_editor_subsystem(u.EditorActorSubsystem)
assert not lib.does_asset_exist(target), 'Garden map exists'

def load_file(name,ext,kind):
    path = art+'/'+name
    if ext=='glb': path += '/StaticMeshes/'+name
    if lib.does_asset_exist(path): return u.load_asset(path)
    task = u.AssetImportTask()
    task.filename = str(root/(name+'.'+ext))
    task.destination_path = art
    task.automated = True
    task.save = False
    task.replace_existing = False
    tools.import_asset_tasks([task])
    return next(x for x in task.get_objects() if isinstance(x,kind))

def material(name,roughness,foliage):
    path = art+'/'+name
    if lib.does_asset_exist(path): return u.load_asset(path)
    m = tools.create_asset(name,art,u.Material,u.MaterialFactoryNew())
    m.set_editor_property('two_sided',foliage or atelier)
    m.set_editor_property('used_with_instanced_static_meshes',True)
    m.set_editor_property('used_with_nanite',True)
    node = mel.create_material_expression(m,u.MaterialExpressionTextureSample,-540,-40)
    node.set_editor_property('texture',pigment)
    assert mel.connect_material_property(node,'RGB',u.MaterialProperty.MP_BASE_COLOR)
    if atelier:
        packed = mel.create_material_expression(m,u.MaterialExpressionTextureSample,-540,350)
        packed.set_editor_property('texture',finish)
        packed.set_editor_property('sampler_type',u.MaterialSamplerType.SAMPLERTYPE_MASKS)
        assert mel.connect_material_property(packed,'R',u.MaterialProperty.MP_ROUGHNESS)
        assert mel.connect_material_property(packed,'G',u.MaterialProperty.MP_METALLIC)
        assert mel.connect_material_property(packed,'B',u.MaterialProperty.MP_AMBIENT_OCCLUSION)
    else:
        rough = mel.create_material_expression(m,u.MaterialExpressionScalarParameter,-230,200)
        rough.set_editor_property('parameter_name','Matte')
        rough.set_editor_property('default_value',roughness)
        assert mel.connect_material_property(rough,'',u.MaterialProperty.MP_ROUGHNESS)
    if foliage:
        fill = mel.create_material_expression(m,u.MaterialExpressionMultiply,-240,20)
        fill.set_editor_property('const_b',.081)
        assert mel.connect_material_expressions(node,'RGB',fill,'A')
        assert mel.connect_material_property(fill,'',u.MaterialProperty.MP_EMISSIVE_COLOR)
    assert lib.save_loaded_asset(m,False)
    return m

if atelier:
    finish = load_file('AtelierFinish','png',u.Texture2D)
    finish.set_editor_property('srgb',False)
    finish.set_editor_property('compression_settings',u.TextureCompressionSettings.TC_MASKS)
    finish.set_editor_property('mip_gen_settings',u.TextureMipGenSettings.TMGS_NO_MIPMAPS)
    assert lib.save_loaded_asset(finish,False)
pigment = load_file('AtelierColor' if atelier else 'GardenPigments','png',u.Texture2D)
pigment.set_editor_property('srgb',True)
pigment.set_editor_property('mip_gen_settings',u.TextureMipGenSettings.TMGS_NO_MIPMAPS)
assert lib.save_loaded_asset(pigment,False)
leaf = material('M_GardenLeaf',.78,True)
solid = material('M_GardenSolid',.83,False)
meshes = {}
for name in json.loads((root/'models.json').read_text()):
    mesh = load_file(name,'glb',u.StaticMesh)
    mesh.set_material(0,leaf if name.startswith(('Petals','Herb','Produce')) else solid)
    assert lib.save_loaded_asset(mesh,False)
    meshes[name] = mesh
    u.log('MEADOW asset '+name+' '+str(mesh.get_bounds()))

world = editor.load_map(base)
assert world.get_path_name().split('.')[0]==base
assert editor.save_map(world,target)
world = editor.load_map(target)
assert world.get_path_name().split('.')[0]==target
actors = sorted(eas.get_all_level_actors(),key=lambda a:a.get_actor_label())
groups = defaultdict(list)
counts = Counter()
rng = random.Random(399)
rnd = rng.uniform
def add(name,x,y,z,scale,yaw=None):
    if isinstance(scale,(int,float)): scale = [scale]*3
    rotation = u.Rotator(pitch=0,yaw=rnd(0,360) if yaw is None else yaw,roll=0)
    groups[name].append(u.Transform(location=[x,y,z],rotation=rotation,scale=scale))

def plant(x,y,r=1):
    add('Herb2',x,y,0,r)
    for i in range(2):
        add('Herb'+str(i),x+rnd(-5,5),y+rnd(-5,5),0,r*rnd(.68,.95))
    if rng.random()<.32: add('Petals'+str(rng.randrange(2)),x+4,y-4,0,.85*r)

for a in actors:
    if isinstance(a,u.TownScenery):
        c = a.get_editor_property('pieces')
        name = c.static_mesh.get_name()
        for old,new in [('Grass','Herb'),('Bloom','Petals'),('Gravel','Chips'),('Boulder','Crag')]:
            if name.startswith(old):
                count = c.get_instance_count()
                c.set_static_mesh(meshes[new+name[-1]])
                assert c.get_instance_count()==count
                counts[old]+=count
        continue
    if not isinstance(a,u.StaticMeshActor): continue
    c = a.static_mesh_component
    name = c.static_mesh.get_name()
    if not name.startswith(('tree','hills','rock_single')): continue
    # TownWalkMap reads original mesh names and world bounds, even for hidden actors.
    p,b = a.get_actor_bounds(False)
    a.set_actor_hidden_in_game(True)
    c.set_visibility(False)
    c.set_cast_shadow(False)
    a.set_folder_path('Garden/Navigation')
    x,y = p.x,p.y
    if name.startswith('rock_single'):
        counts['rocks']+=1
        k = {'A':1,'C':0,'E':2}[name[-1]]
        tall = [15,10,12][k]
        size = min(b.x,b.y)
        add('Crag'+str(k),x,y,.25,[size/16,size/15,2*b.z/tall*1.02])
        plant(x+size*.67,y+size*.35,.91)
    elif name.startswith('tree_single'):
        counts['trees']+=1
        add('Fir'+str(rng.randrange(3)),x,y,0,(p.z+b.z)*.0102)
        for i in range(4):
            a0 = i*1.57+rnd(-.34,.34)
            plant(x+math.cos(a0)*19,y+math.sin(a0)*19,rnd(.75,1.08))
    else:
        counts['groves']+=1
        n = 3 if name.endswith('_small') else 5 if name.endswith('_medium') else 7
        s = min(b.x,b.y)*.52
        angle = rnd(0,6.28)
        for j in range(n):
            a0 = angle+j*math.tau/(n-1)
            r = 0 if not j else s*rnd(.87,1.11)
            tx,ty = x+math.cos(a0)*r,y+math.sin(a0)*r
            height = min(139,p.z+b.z)*(.99 if not j else rnd(.54,.86))
            add('Fir'+str(rng.randrange(3)),tx,ty,0,height/100)
            if j%2: plant(tx+8,ty+4,1.14)
        if name.startswith('hills'):
            for j in range(3):
                add('Crag'+str(j),x+rnd(-37,37),y+rnd(-37,37),0,rnd(1.6,2.6))
u.log('MEADOW replaced '+str(counts))
assert counts==Counter(Grass=20435,Bloom=2441,Gravel=874,Boulder=328,trees=32,groves=53,rocks=48)
if atelier:
    add('Produce',52,113,.45,1.12,-9)
    add('Sheaf',-318,-692,.35,1.09,-6)
    add('Anvil',751,-102,.35,1.06,14)
else:
    add('Produce',54,112,.45,1.15,-16)
    add('Sheaf',-318,-692,.35,1.16,-6)
    add('Anvil',745,-106,.35,1.13,16)
for name,items in sorted(groups.items()):
    actor = eas.spawn_actor_from_class(u.TownScenery,u.Vector(0,0,0),u.Rotator())
    actor.set_actor_label('Garden_'+name)
    actor.set_folder_path('Garden/Landmarks' if name in ['Produce','Sheaf','Anvil'] else 'Garden/PlantsAndRocks')
    c = actor.get_editor_property('pieces')
    c.set_static_mesh(meshes[name])
    c.set_cast_shadow(name not in ('Herb0','Herb1'))
    c.add_instances(items,False,True,False)
    assert c.get_instance_count()==len(items)
    u.log('MEADOW placed '+name+' '+str(len(items)))
assert world.get_path_name().split('.')[0]==target
assert editor.save_map(world,target)
u.log('MEADOW saved '+target)
