# значок игры: мордочка кота из тех же моделей
import bpy, sys, os, math
sys.path.insert(0, os.path.dirname(__file__)); from bl import *
src=open(os.path.dirname(__file__)+'/preview.py').read()
C=os.path.dirname(os.path.dirname(os.path.abspath(__file__)))+'/game/assets/cat/'; exec(src[src.index('def imp('):src.index('sc=bpy.context.scene')])
reset(); cat((0,0,0),'idle','beret')
sc=bpy.context.scene
cam=bpy.data.cameras.new('c'); cam.type='ORTHO'; cam.ortho_scale=1.62; co=bpy.data.objects.new('c',cam); sc.collection.objects.link(co)
co.location=B((0,1.28,8)); co.rotation_euler=(math.pi/2,0,0); sc.camera=co
sc.render.engine='CYCLES'; sc.cycles.samples=24; sc.view_settings.view_transform='Standard'; sc.render.film_transparent=True
sc.render.resolution_x=sc.render.resolution_y=512; sc.render.filepath=sys.argv[-1]; bpy.ops.render.render(write_still=True)
