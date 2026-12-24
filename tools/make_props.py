# Модели Poly Haven (CC0) → игровые GLB: разбивка наборов, упрощение сетки, текстуры 1k JPEG.
# python make_props.py <папка ph/m> <папка вывода> <номер потока> <всего потоков>
import bpy,sys,os,math,json
SRC,OUT,k,n=sys.argv[-4],sys.argv[-3],int(sys.argv[-2]),int(sys.argv[-1])
# имя: (модель, фильтр узлов или None, треугольников, центр в 0 по XZ и низ в 0)
J={}
def a(out,src,tris,flt=None,**kw): J[out]=dict(src=src,tris=tris,flt=flt,**kw)
for s,t in dict(ammo_box=3000,barrel_stove=5000,boombox=6000,cardboard_box_01=3000,cement_bag=900,classic_laptop=6000,concrete_road_barrier=5000,covered_car=11000,dead_tree_trunk=5000,dead_tree_trunk_02=6000,electric_stove=8000,hanging_industrial_lamp=4000,industrial_storage_cart=8000,medical_box=3000,metal_jerrycan_green=4000,namaqualand_boulder_03=4000,old_bed_frame=9000,old_gas_mask=6000,old_tyre=2000,overhead_crane=26000,painted_wooden_cabinet=2500,painted_wooden_chair_01=900,plastic_bottle_gallon=2000,plastic_crate_01=4000,portable_generator=11000,pot_enamel_01=3000,root_cluster_01=9000,rusted_spade_01=2500,rusted_wheel_rim_01=3000,single_root=3000,standing_picture_frame_01=1500,steel_frame_shelves_01=4000,street_lamp_01=6000,trashbag=2500,tree_stump_01=6000,utility_box_01=3500,vintage_crutches_01=3000,vintage_electric_kettle=4000,vintage_oil_lamp=6000,vintage_radio_transceiver=14000,wall_clock=2500,wheelchair_01=14000,wooden_bucket_01=2500,wooden_crate_01=3000,wooden_ladder=3000,wooden_military_crate=6000,wooden_table_02=900,Barrel_01=1800,barrel_03=1500,Sofa_01=4000,Television_01=1200,modular_electricity_poles=30000,modular_chainlink_fence=25000,dead_quiver_trunk=4000,russian_food_cans_01=1000).items(): a(s,s,t)
a('old_military_crate','old_military_crate',5000,'_b'); a('old_military_crate2','old_military_crate',5000,'_a')
a('cigarette_pack','cigarette_pack',4000); a('service_pistol','service_pistol',8000,['pistol_a','slide_a','magazine_loaded','hammer_a','trigger_a']); a('rubber_boots','rubber_boots',5000,['dirty_l','dirt_r'])
a('tea_set_01','tea_set_01',7000); a('vintage_suitcase','vintage_suitcase',4000,'_01_')
for l in 'abc': a('dry_branches_'+l,'dry_branches_medium_01',1800,'_'+l)
for l in 'abcd': a('shrub_02_'+l,'shrub_02',5000,'_'+l,veg=1); a('shrub_03_'+l,'shrub_03',2000,'_'+l,veg=1)
a('bark_debris','bark_debris_01',5000)
for l in ('large_a','large_b','large_c','tall_a','tall_b','mid_a'): a('grass_'+l,'grass_medium_01',2600,'_'+l+'_LOD0',veg=1)
a('grass2','grass_medium_02',2600,'_e',veg=1); a('nettle','nettle_plant',3500,'_tall_a_LOD0',veg=1); a('weed','weed_plant_02',2000,'_a_LOD0',veg=1)
a('searsia_a','searsia_lucida',16000,'_a_LOD0',veg=1); a('searsia_b','searsia_lucida',12000,'_e_LOD0',veg=1)
for i,(name,j) in enumerate(sorted(J.items())):
    if i%n!=k or os.path.exists(f'{OUT}/{name}.glb'): continue
    try:
        bpy.ops.wm.read_factory_settings(use_empty=True); s=j['src']; bpy.ops.import_scene.gltf(filepath=f'{SRC}/{s}/{s}.gltf')
        f=j['flt']; f=[f] if isinstance(f,str) else f; O=[o for o in bpy.context.scene.objects if o.type=='MESH']
        if f:
            def ok(o):
                nm=o.name.split('.')[0].replace(s,''); return any((nm+'|').endswith(x+'|') or (x.endswith('_') and x in nm) or (len(x)>4 and nm.endswith(x)) for x in f)
            K=[o for o in O if ok(o)]
            for o in O:
                if o not in K: bpy.data.objects.remove(o)
            O=K
        assert O,'пусто'
        bpy.ops.object.select_all(action='DESELECT')
        for o in O: o.select_set(True)
        bpy.context.view_layer.objects.active=O[0]; bpy.ops.object.parent_clear(type='CLEAR_KEEP_TRANSFORM'); bpy.ops.object.make_single_user(object=True,obdata=True)
        if len(O)>1: bpy.ops.object.join()
        o=bpy.context.view_layer.objects.active; bpy.ops.object.transform_apply(location=True,rotation=True,scale=True)
        for x in list(bpy.context.scene.objects):
            if x!=o: bpy.data.objects.remove(x)
        T=sum(len(p.vertices)-2 for p in o.data.polygons)
        if T>j['tris']*1.1:
            m=o.modifiers.new('w','WELD'); m.merge_threshold=1e-5; d=o.modifiers.new('d','DECIMATE'); d.ratio=j['tris']/T; bpy.ops.object.modifier_apply(modifier='w'); bpy.ops.object.modifier_apply(modifier='d')
        V=[v.co for v in o.data.vertices]; lo=[min(v[a] for v in V) for a in range(3)]; hi=[max(v[a] for v in V) for a in range(3)]
        cx,cy=(lo[0]+hi[0])/2,(lo[1]+hi[1])/2
        for v in o.data.vertices: v.co.x-=cx; v.co.y-=cy; v.co.z-=lo[2]
        kw=dict(export_image_format='AUTO') if j.get('veg') else dict(export_image_format='JPEG',export_image_quality=88)
        bpy.ops.export_scene.gltf(filepath=f'{OUT}/{name}.glb',export_format='GLB',use_selection=False,export_yup=True,export_animations=False,**kw)
        T2=sum(len(p.vertices)-2 for p in o.data.polygons)
        print('ГОТОВО',name,T,'→',T2,round(os.path.getsize(f'{OUT}/{name}.glb')/1e6,2),'МБ',[round(hi[a]-lo[a],2) for a in (0,2,1)],flush=True)
    except Exception as e: print('ОШИБКА',name,e,flush=True)
print('КОНЕЦ',k)
