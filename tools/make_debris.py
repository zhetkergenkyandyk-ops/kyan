# Мелочь для эффектов: комья земли, камни, битый кирпич и бетон, гильза, пыж. python make_debris.py <game> 
import sys,os,math,bpy,bmesh; sys.path.insert(0,os.path.dirname(os.path.abspath(__file__))); from blib import *; from mathutils import noise as NZ, Vector as V
G=os.path.abspath(sys.argv[-1])
def out(n):
    bpy.ops.object.select_all(action='SELECT'); bpy.ops.export_scene.gltf(filepath=f'{G}/models/{n}.glb',export_format='GLB',use_selection=True,export_image_format='JPEG',export_image_quality=88); print(n)
def tex(n,rough=.95):
    m=bpy.data.materials.new(n); m.use_nodes=True; b=[x for x in m.node_tree.nodes if x.type=='BSDF_PRINCIPLED'][0]; t=m.node_tree.nodes.new('ShaderNodeTexImage'); im=bpy.data.images.load(f'{G}/tex/{n}_d.jpg'); im.scale(256,256); t.image=im; m.node_tree.links.new(t.outputs[0],b.inputs['Base Color']); b.inputs['Roughness'].default_value=rough; return m
def lump(name,t,seed,amp,sq=(1,1,1),cube=False,fr=1.4):
    reset(); bm=bmesh.new()
    if cube: bmesh.ops.create_cube(bm,size=1.2); bmesh.ops.subdivide_edges(bm,edges=bm.edges,cuts=3,use_grid_fill=True)
    else: bmesh.ops.create_icosphere(bm,subdivisions=3,radius=.7)
    uv=bm.loops.layers.uv.new('u')
    for v in bm.verts: p=v.co.copy(); q=p+V((seed*7.3,seed,0)); v.co=V((p.x*sq[0],p.y*sq[1],p.z*sq[2]))+p.normalized()*(NZ.noise(q*fr)*amp+NZ.noise(q*fr*3.1)*amp*.4)
    bm.normal_update()
    for f in bm.faces:
        n=f.normal; k=max(range(3),key=lambda i:abs(n[i])); a,b=[i for i in range(3) if i!=k]
        for l in f.loops: l[uv].uv=(l.vert.co[a]*.35+seed*.13,l.vert.co[b]*.35)
    me=bpy.data.meshes.new(name); bm.to_mesh(me); bm.free(); o=bpy.data.objects.new(name,me); bpy.context.scene.collection.objects.link(o); me.materials.append(tex(t))
    for p in me.polygons: p.use_smooth=not cube
    out(name)
lump('clod','brown_mud_03',1,.55); lump('stone','concrete_debris',2,.35,(1,.8,.6)); lump('brickbit','brick_wall_10',3,.16,(1,.55,.42),True); lump('concbit','concrete_wall_008',4,.30,(1,.8,.5),True)
def metal(n,c,r,me): m=mat(n,c); b=[x for x in m.node_tree.nodes if x.type=='BSDF_PRINCIPLED'][0]; b.inputs['Base Color'].default_value=(*c,1); b.inputs['Roughness'].default_value=r; b.inputs['Metallic'].default_value=me; return m
reset(); m=metal('steelcase',(.23,.20,.12),.38,.9); lathe([(0,.0050),(.0012,.0050),(.0016,.0044),(.0026,.0044),(.003,.0050),(.030,.0047),(.0335,.0031),(.0395,.0030),(.0395,.0026),(.012,.0026)],(0,-.02,0),(0,1,0),m,14); out('casing')
reset(); a=metal('brass',(.62,.42,.16),.3,1.); b=metal('hull',(.30,.035,.03),.45,0.); lathe([(0,.0111),(.0016,.0111),(.0018,.0102),(.016,.0102)],(0,-.03,0),(0,1,0),a,18); lathe([(.0155,.0102),(.066,.0102),(.066,.0092),(.03,.0092)],(0,-.03,0),(0,1,0),b,18); out('hull')
