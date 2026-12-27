"""Снимает портреты всех монстров движком (нужен пропатченный Quanta: capture_photo).
python3 tools/render_portraits.py /путь/к/quanta [id ...]"""
import json, math, os, shutil, struct, subprocess, sys, tempfile
from pathlib import Path

ROOT = Path(__file__).resolve().parent
GAME = ROOT.parent / 'game'
sys.path.insert(0, str(ROOT))
from monsters_def import M


def height(i):
    with open(GAME / 'assets' / 'monsters' / (i + '.glb'), 'rb') as f:
        f.read(12)
        n, _ = struct.unpack('<II', f.read(8))
        js = json.loads(f.read(n))
    a = js['accessors'][js['meshes'][0]['primitives'][0]['attributes']['POSITION']]
    return a['max'][1], a['min'][0], a['max'][0]


def main():
    exe = sys.argv[1]
    ids = sys.argv[2:] or list(M)
    tmp = Path(tempfile.mkdtemp(prefix='portraits_'))
    (tmp / 'assets').symlink_to(GAME / 'assets')
    (tmp / 'project.quanta').write_text('[application]\nconfig/name="qportraits"\nrun/main_scene="res://main.tscn"\n\n'
                                        '[display]\nwindow/width=600\nwindow/height=750\n\n[rendering]\nquality=3\n')
    (tmp / 'main.tscn').write_text('[quanta_scene format=1]\n\n[node name="Main" type="Node3D"]\nscript = "res://main.lua"\n')
    items = []
    for i in ids:
        h, x0, x1 = height(i)
        items.append('{"%s",%.3f,%.3f}' % (i, h, x1 - x0))
    (tmp / 'main.lua').write_text('''
local list = {%s}
local i, frame, cur = 1, 0, nil
local cam, key, rim
function _ready()
  local env = Node.new("WorldEnvironment"); env.background_mode=1; env.background_color=Color(0.012,0.012,0.018)
  env.ambient_light_color=Color(0.35,0.4,0.55); env.ambient_light_energy=0.3; env.ssao_enabled=true; env.glow_enabled=true
  env.vignette=0.45; env.film_grain=0.12; env.volumetric_fog_enabled=true; env.volumetric_fog_density=0.012; self:add_child(env)
  cam = Node.new("Camera3D"); cam.fov=36; cam.current=true; cam.rotation=Vector3(0,PI,0); self:add_child(cam)
  key = Node.new("SpotLight3D"); key.spot_range=40; key.spot_angle=34; key.light_energy=16; key.light_color=Color(1.0,0.93,0.82); key.shadow_enabled=true; cam:add_child(key)
  rim = Node.new("OmniLight3D"); rim.omni_range=7; rim.light_energy=7; rim.light_color=Color(0.45,0.6,1.0); self:add_child(rim)
  local red = Node.new("OmniLight3D"); red.position=Vector3(1.8,0.4,0.9); red.omni_range=5; red.light_energy=2.5; red.light_color=Color(1.0,0.2,0.12); self:add_child(red)
  local fl = Node.new("MeshInstance3D"); fl.mesh=5; fl.plane_size=Vector2(30,30); fl.albedo_color=Color(0.1,0.085,0.075); fl.roughness=0.75; self:add_child(fl)
end
function _process(dt)
  local it = list[i]
  if not it then quit(); return end
  if frame == 0 then
    local g = Node.new("MeshInstance3D"); g.mesh=9; g.mesh_file="res://assets/monsters/"..it[1]..".glb"; g.rotation=Vector3(0,-0.28,0)
    g.animation="idle"; g.animation_autoplay=true; self:add_child(g); cur = g
    local h, w = it[2], it[3]
    local d = math.max(h*1.6, math.min(w, h*1.4)*1.7) + 0.35
    cam.position = Vector3(0, h*0.52, -d)
    key.position = Vector3(1.4, h*0.45+0.5, 0.4)
    key.rotation = Vector3(-math.atan((h*0.45+0.5)/d)*0.8, math.atan(1.4/d)*0.9, 0)
    rim.position = Vector3(-1.4, h*0.9, 1.3)
  end
  frame = frame + 1
  if frame == 5 then capture_photo(it[1]..".jpg") end
  if frame == 7 then cur:queue_free(); frame = 0; i = i + 1 end
end
''' % ','.join(items))
    cfg = Path(os.environ.get('XDG_CONFIG_HOME', Path.home() / '.config')) / 'quanta' / 'games' / 'qportraits'
    shutil.rmtree(cfg, ignore_errors=True)
    r = subprocess.run(['xvfb-run', '-a', '-s', '-screen 0 1280x1024x24', exe, '--run', str(tmp), '--shot', str(tmp / 'end.png'),
                        '--frames', str(len(ids) * 8 + 10)], capture_output=True, text=True, timeout=1800)
    print('\n'.join(l for l in (r.stdout + r.stderr).splitlines() if 'rror' in l or 'arn' in l)[:3000])
    out = GAME / 'assets' / 'portraits'
    out.mkdir(exist_ok=True)
    got = 0
    for i in ids:
        src = cfg / (i + '.jpg')
        if src.exists():
            shutil.copy(src, out / (i + '.jpg')); got += 1
        else:
            print('нет портрета', i, '(искал в', cfg, ')')
    print('портретов:', got)
    shutil.rmtree(tmp)


if __name__ == '__main__':
    main()
