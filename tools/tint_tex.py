# Подгонка текстур под общий тон: мешки темнее и грязнее, земля серее. python tint_tex.py <исходники ph/t> <game/tex>
import sys,numpy as np; from PIL import Image
S,D=sys.argv[1:]
def f(n,mul,sat=1.,noise=0,size=None):
    a=np.asarray(Image.open(f'{S}/{n}_d.jpg').convert('RGB')).astype(float); g=a.mean(-1,keepdims=True); a=(g+(a-g)*sat)*np.array(mul)
    if noise: r=np.random.default_rng(1).random((9,9)); r[-1]=r[0]; r[:,-1]=r[:,0]; m=np.asarray(Image.fromarray((r*255).astype('uint8')).resize(a.shape[1::-1],Image.BICUBIC))/255.; a*=(1-noise*m[...,None])
    Image.fromarray(a.clip(0,255).astype('uint8')).save(f'{D}/{n}_d.jpg',quality=88)
f('brown_mud_dry',(.60,.58,.56),.62); f('red_brick_03',(.95,.92,.90),.85); f('worn_brick_wall',(1.0,.98,.94),.9); f('brown_mud_rocks_01',(.95,.92,.88),.8)
f('hessian_230',(.60,.55,.45),.9,.45); f('excavated_soil_wall',(.62,.60,.58),.7); f('brown_mud_leaves_01',(.79,.80,.76),.54); f('withered_grass',(.80,.74,.62),.8); f('brown_mud_03',(.8,.76,.72),.75); f('rough_linen',(.45,.45,.38),.7,.5); f('raw_plank_wall',(.72,.68,.62),.7); f('weathered_planks',(.95,.9,.82),.8)
f('cracked_concrete_wall',(.72,.70,.67),.8); f('worn_plaster_wall',(.75,.72,.68),.8); f('concrete_debris',(.72,.70,.67),.8); f('damaged_concrete_floor',(.8,.78,.75),.8); f('concrete_wall_008',(.75,.74,.71),.8); f('decrepit_wallpaper',(.82,.78,.72),.85); f('rebar_reinforced_concrete',(.75,.73,.7),.8); f('painted_metal_shutter',(.7,.7,.7),.7)
f('rusty_metal_02',(.50,.42,.42),.62)
import os,glob
for p in glob.glob(D+'/*_[an].jpg'):   # карты рельефа и шероховатости: 1k достаточно
    if os.path.basename(p)[-5] == 'a':
        im=Image.open(p)
        if im.size[0]>1024: im.resize((1024,1024),Image.LANCZOS).save(p,quality=85)
for p in glob.glob(D+'/*_d.jpg')+glob.glob(D+'/*_n.jpg'):
    if os.path.getsize(p)>2.2e6: Image.open(p).save(p,quality=82)
