# Газета на стойке: python3 tools/paper.py путь/к/репозиторию (нужны bpy и pillow)
import sys, math, random, bpy
from PIL import Image, ImageDraw, ImageFont
root = sys.argv[1]; out = root + '/game/assets/acc/'
W, H = 512, 360
im = Image.new('RGB', (W, H), (250, 242, 222)); d = ImageDraw.Draw(im); rnd = random.Random(3)
font = lambda s: ImageFont.truetype(root + '/game/ui_font.ttf', s)
ink = (62, 34, 70)
d.rectangle((6, 6, W - 7, H - 7), outline=ink, width=5)
d.text((W / 2, 52), 'МурТаймс', font=font(78), fill=ink, anchor='mm')
d.rectangle((22, 100, W - 22, 108), fill=(226, 70, 70))
d.rectangle((26, 126, 236, 270), fill=(120, 184, 240))
d.ellipse((92, 172, 170, 244), fill=(245, 150, 60))
for s in (-1, 1): d.polygon([(131 + s * 38, 196), (131 + s * 36, 142), (131 + s * 8, 176)], fill=(245, 150, 60))
for s in (-1, 1): d.ellipse((131 + s * 17 - 6, 196, 131 + s * 17 + 6, 210), fill=ink)
for y in range(130, 276, 20):
    d.rectangle((258, y, 258 + rnd.randint(170, 228), y + 8), fill=(120, 96, 120))
for x in (26, 190, 354):
    for y in range(292, 338, 15): d.rectangle((x, y, x + rnd.randint(100, 134), y + 6), fill=(150, 130, 148))
im.save(out + 'paper.jpg', quality=90)
# модель: газета со сгибом посередине
bpy.ops.wm.read_factory_settings(use_empty=True)
NX, NZ = 8, 2; w, dp = .64, .45
verts, uvs, faces = [], [], []
for j in range(NZ + 1):
    for i in range(NX + 1):
        u, v = i / NX, j / NZ
        x = (u - .5) * w; y = (v - .5) * dp   # y в Blender = -z в игре
        z = .012 + .022 * abs(u - .5) * 2 * (1 - abs(u - .5)) * 2 + v * .085
        verts.append((x, y, z)); uvs.append((u, v))
for j in range(NZ):
    for i in range(NX):
        a = j * (NX + 1) + i; faces.append((a, a + 1, a + NX + 2, a + NX + 1))
n = len(verts)
# толщина стопки: бока вниз
rim = [i for i in range(NX + 1)] + [j * (NX + 1) + NX for j in range(1, NZ + 1)] + [NZ * (NX + 1) + i for i in range(NX - 1, -1, -1)] + [j * (NX + 1) for j in range(NZ - 1, 0, -1)]
base = {}
for k in rim:
    base[k] = len(verts); x, y, z = verts[k]; verts.append((x, y, .0)); uvs.append((.01, .5))
    verts_top = len(verts); 
side = []
for a, b in zip(rim, rim[1:] + rim[:1]):
    side.append((b, a, base[a], base[b]))
me = bpy.data.meshes.new('paper'); me.from_pydata(verts, [], faces + side); me.update()
layer = me.uv_layers.new(name='UVMap')
for p in me.polygons:
    for li in p.loop_indices: layer.data[li].uv = uvs[me.loops[li].vertex_index]
o = bpy.data.objects.new('paper', me); bpy.context.scene.collection.objects.link(o)
o.data.materials.append(bpy.data.materials.new('m'))
o.select_set(True)
bpy.ops.export_scene.gltf(filepath=out + 'paper.glb', export_format='GLB', use_selection=True, export_yup=True, export_animations=False)
print('ok', len(me.polygons))
