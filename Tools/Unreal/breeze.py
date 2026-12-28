"""Install the client lake/foliage pass in a fresh copy of the avenue only."""
import unreal as u
from pathlib import Path
from collections import Counter
import json
root=Path(u.Paths.convert_relative_path_to_full(u.Paths.project_dir()))
src=root/'Saved/Terrain/Breeze'
shaders=root/'Tools/Unreal/shaders'
art='/Game/AITown/Art/Breeze'
base='/Game/AITown/Maps/Paved_Avenue_L_ToyTown_Meadow_v4'
target='/Game/AITown/Maps/Breeze_Paved_Avenue_L_ToyTown_Meadow_v4'
lib=u.EditorAssetLibrary
editor=u.EditorLoadingAndSavingUtils
mel=u.MaterialEditingLibrary
eas=u.get_editor_subsystem(u.EditorActorSubsystem)
tools=u.AssetToolsHelpers.get_asset_tools()
mp=u.MaterialProperty
plan=json.loads((src/'plan.json').read_text())
def setp(x,**vals):
    for k,v in vals.items(): x.set_editor_property(k,v)
    return x
def save(x):
    assert lib.save_loaded_asset(x,False),x
    return x
def asset(name,glb=False):
    path=art+'/'+name+('/StaticMeshes/'+name if glb else '')
    if lib.does_asset_exist(path):return u.load_asset(path)
    task=u.AssetImportTask()
    task.filename=str(src/(name+('.glb' if glb else '.png')))
    task.destination_path=art
    task.automated=True
    task.save=True
    task.replace_existing=False
    tools.import_asset_tasks([task])
    obj=u.load_asset(path)
    assert obj
    return obj
def field():
    if lib.does_asset_exist(art+'/MPC_TownWind'):return u.load_asset(art+'/MPC_TownWind')
    m=tools.create_asset('MPC_TownWind',art,u.MaterialParameterCollection,u.MaterialParameterCollectionFactoryNew())
    items=[('Wind',(.86,.51,1.,0))]+[('Bend'+str(i),(0,0,0,0)) for i in range(6)]+[('Ring'+str(i),(0,0,2,0)) for i in range(4)]
    params=[setp(u.CollectionVectorParameter(),parameter_name=k,default_value=u.LinearColor(*v)) for k,v in items]
    return save(setp(m,vector_parameters=params))
wind=field()
u.log('WIND field '+str([str(i.get_editor_property('parameter_name')) for i in wind.get_editor_property('vector_parameters')]))
def node(mat,typename,x,y,**props):
    return setp(mel.create_material_expression(mat,getattr(u,'MaterialExpression'+typename),x,y),**props)
def link(a,b,slot='',pin=''):
    assert mel.connect_material_expressions(a,pin,b,slot),(a,b,slot)
def wire(a,key,pin=''):
    assert mel.connect_material_property(a,pin,getattr(mp,'MP_'+key)),(a,key,pin)
def constants(mat,num,slot):
    wire(node(mat,'Constant',-310,600+int(num*100),r=num),slot)
def common(m,prefix,count):
    w=node(m,'WorldPosition',-1530,20,world_position_shader_offset=u.WorldPositionIncludedOffsets.WPT_EXCLUDE_ALL_SHADER_OFFSETS)
    args={'Place':w,'Clock':node(m,'Time',-1170,150)}
    for i,k in enumerate(['Wind']+[prefix+str(j) for j in range(count)]):
        args[k]=node(m,'CollectionParameter',-1160,290+i*164,collection=wind,parameter_name=k)
    return args
def code(m,label,body,args,extra=()):
    t=u.CustomMaterialOutputType.CMOT_FLOAT3
    params=[setp(u.CustomInput(),input_name=k) for k in args]
    outputs=[setp(u.CustomOutput(),output_name=k,output_type=t) for k in extra]
    expr=node(m,'Custom',-590,180,description=label,output_type=t,inputs=params,additional_outputs=outputs,code=body)
    for k,v in args.items():link(v,expr,k)
    return expr
def make(name,parent=None):
    path=art+'/'+name
    if lib.does_asset_exist(path):return u.load_asset(path),False
    if parent:
        return lib.duplicate_asset('/Game/AITown/Art/'+parent,path),True
    return tools.create_asset(name,art,u.Material,u.MaterialFactoryNew()),True
def lake():
    m,new=make('M_Glasswater')
    if not new: mel.delete_all_material_expressions(m)
    args=common(m,'Ring',4)
    for i,(slot,name) in enumerate([('Shelf','LakeBottom'),('DepthMap','Shoal'),('Fetch','Fetch')]):
        tex=asset(name)
        if i!=2:
            setp(tex,address_x=u.TextureAddress.TA_CLAMP,address_y=u.TextureAddress.TA_CLAMP)
        if i: setp(tex,srgb=False,compression_settings=u.TextureCompressionSettings.TC_MASKS)
        save(tex)
        s=node(m,'TextureObject',-1130,-600+i*212,texture=tex)
        if i:setp(s,sampler_type=u.MaterialSamplerType.SAMPLERTYPE_MASKS)
        args[slot]=s
    setp(m,tangent_space_normal=False,used_with_nanite=True)
    c=code(m,'Wind, shoal and wave fronts',(shaders/'TownLake.ush').read_text(),args,['LakeNormal','Glint'])
    wire(c,'BASE_COLOR')
    wire(c,'NORMAL','LakeNormal')
    wire(c,'EMISSIVE_COLOR','Glint')
    constants(m,.265,'ROUGHNESS')
    constants(m,.37,'SPECULAR')
    return save(m)
water=lake()
u.log('WIND lake material')
def foliage(name,parent,height,flex,push=0,pad=False):
    m,new=make('M_'+name,parent)
    if not new and mel.get_material_property_input_node(m,mp.MP_WORLD_POSITION_OFFSET):
        return m
    args=common(m,'Bend',6 if push else 0)
    space=u.MaterialPositionTransformSource
    local=node(m,'TransformPosition',-1160,-195,transform_source_type=space.TRANSFORMPOSSOURCE_WORLD,transform_type=space.TRANSFORMPOSSOURCE_INSTANCE)
    link(args['Place'],local)
    args['LocalPoint']=local
    defs={'HEIGHT':float(height),'FLEX':float(flex),'PUSH':float(push),'FLOAT_PAD':int(pad),'PRESS':int(push>0)}
    body=''.join('#define '+k+' '+str(v)+'\n' for k,v in defs.items())+(shaders/'TownLeaves.ush').read_text()+'\n'+''.join('#undef '+k+'\n' for k in defs)
    c=code(m,'Wind '+name,body,args)
    wire(c,'WORLD_POSITION_OFFSET')
    setp(m,max_world_position_offset_displacement=float(max(4,flex*2+push*1.6)))
    return save(m)
leaf='Atelier/M_GardenLeaf'
solid='Atelier/M_GardenSolid'
wheat='Farm/M_CropColor'
types={'Herb':foliage('Pasture',leaf,9,2.45,6),'Petals':foliage('Daisy',leaf,14,2.65,8),
       'Fir':foliage('Needles',solid,102,8.5),'WheatGold':foliage('RyeGold',wheat,33,8,19),
       'WheatYoung':foliage('RyeYoung',wheat,13,4,10)}
rush=foliage('Rush',leaf,51,6)
pad=foliage('Pad',leaf,8,1,0,True)
stone=u.load_asset('/Game/AITown/Art/'+solid)
meshes={}
for name in plan:
    ob=asset(name,True)
    ob.set_material(0,stone if name.startswith('Bank') else rush if name.startswith('Bulrush') else pad)
    meshes[name]=save(ob)
u.log('WIND models ready')
def load(path):
    world=editor.load_map(path)
    assert world.get_path_name().split('.')[0]==path
    return world
if lib.does_asset_exist(target):
    u.log('WIND already saved; source unchanged')
else:
    world=load(base)
    assert editor.save_map(world,target)
    world=load(target)
    counts=Counter()
    for a in list(eas.get_all_level_actors()):
        if isinstance(a,u.StaticMeshActor):
            c=a.static_mesh_component
            n=c.static_mesh.get_name()
            if n.startswith(('waterlily','waterplant')):
                assert eas.destroy_actor(a)
                counts['retired']+=1
            elif n=='MeadowLake':
                c.set_material(0,water)
                counts['water']+=1
            elif 'MeadowWaterBlock' in map(str,a.get_editor_property('tags')):counts['guides']+=1
        if not isinstance(a,u.TownScenery):continue
        c=a.get_editor_property('pieces')
        n=c.static_mesh.get_name()
        if n=='Ripple':
            assert eas.destroy_actor(a)
            continue
        for prefix,m in types.items():
            if n.startswith(prefix):
                c.set_material(0,m)
                setp(c,evaluate_world_position_offset=True,bounds_scale=1.18)
                counts[prefix]+=c.get_instance_count()
    for name,rows in plan.items():
        a=eas.spawn_actor_from_class(u.TownScenery,u.Vector(0,0,0),u.Rotator())
        a.set_actor_label('Shore_'+name)
        a.set_folder_path('Lake/Garden')
        c=a.get_editor_property('pieces')
        c.set_static_mesh(meshes[name])
        setp(c,evaluate_world_position_offset=True,bounds_scale=1.12)
        c.add_instances([u.Transform(location=[x,y,z],rotation=u.Rotator(pitch=0,yaw=a,roll=0),scale=[s,s,s]) for x,y,z,a,s in rows],False,True,False)
        counts[name]=c.get_instance_count()
    u.log('WIND '+str(counts))
    assert counts['water']==1 and counts['guides']==145 and all(counts[k] for k in types)
    assert world.get_path_name().split('.')[0]==target and editor.save_map(world,target)
    load(target)
    u.log('WIND saved '+target)
