#!/usr/bin/env python3
"""Quanta: GLSL (shaders/) → SPIR-V → src/gfx/gen_spv.inc (шейдеры встроены в exe, отдельных файлов нет).
Повторная сборка только при изменении исходников (по хешу)."""
import os, subprocess, sys, hashlib
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'shaders'); OUT = os.path.join(ROOT, 'src', 'gfx', 'gen_spv.inc')
TMP = os.path.join(ROOT, 'build_spv'); os.makedirs(TMP, exist_ok=True)
V = [  # (имя, файл, определения)
  ('fs.vert', 'fs.vert', []),
  ('mesh.vert', 'mesh.vert', []), ('mesh.frag', 'mesh.frag', []), ('mesh_sh.vert', 'mesh.vert', ['SHADOW']), ('mesh_sh.frag', 'mesh.frag', ['SHADOW']), ('mesh_fwd.frag', 'mesh.frag', ['FORWARD']), ('copy_depth.frag', 'copy.frag', []), ('hiz.frag', 'hiz.frag', []),
  ('mesh_pick.frag', 'mesh.frag', ['PICK']), ('mesh_fwd_pick.frag', 'mesh.frag', ['FORWARD', 'PICK']), ('outline.frag', 'outline.frag', []),
  ('mesh_sel.vert', 'mesh.vert', ['SHADOW', 'SELMASK']), ('mesh_sel.frag', 'mesh.frag', ['SHADOW', 'SELMASK']),
  ('light.frag', 'light.frag', []), ('light_rt.frag', 'light.frag', ['RT']), ('rt_gi.frag', 'rt_gi.frag', []), ('rt_refl.frag', 'rt_refl.frag', []), ('rt_skin.comp', 'rt_skin.comp', []),
  ('light_swrt.frag', 'light.frag', ['RT', 'SWRT']), ('rt_gi_sw.frag', 'rt_gi.frag', ['SWRT']), ('rt_refl_sw.frag', 'rt_refl.frag', ['SWRT']),
  ('lut_t.frag', 'skylut.frag', ['TRANSMITTANCE']), ('lut_m.frag', 'skylut.frag', ['MULTISCAT']), ('lut_s.frag', 'skylut.frag', ['SKYVIEW']),
  ('skycube.frag', 'skycube.frag', []), ('prefilter.frag', 'prefilter.frag', []),
  ('ssao.frag', 'ssao.frag', []), ('ao_depth.frag', 'ssao.frag', ['DEPTHONLY']), ('ssgi.frag', 'ssao.frag', ['GI']), ('blur_gi.frag', 'blur.frag', ['GI']), ('blur.frag', 'blur.frag', []), ('ssr.frag', 'ssr.frag', []), ('taa.frag', 'taa.frag', []),
  ('lum_log.frag', 'lum.frag', ['LOG']), ('lum_ad.frag', 'lum.frag', []), ('bloom_down.frag', 'bloom.frag', ['DOWN']), ('bloom_up.frag', 'bloom.frag', []),
  ('post.frag', 'post.frag', []), ('dof.frag', 'dof.frag', []), ('clouds.frag', 'clouds.frag', []), ('vol_inject.comp', 'vol.comp', ['INJECT']), ('vol_int.comp', 'vol.comp', []), ('grid.frag', 'grid.frag', []),
  ('mesh_vx.vert', 'mesh.vert', ['VOXEL']), ('mesh_vx.frag', 'mesh.frag', ['VOXEL']), ('vx_clear.comp', 'vx.comp', ['CLEAR']), ('vx_inject.comp', 'vx.comp', []), ('vx_mip.comp', 'vx.comp', ['MIP']), ('vxgi.frag', 'vxgi.frag', []),
  ('vsm_mark.comp', 'vsm_mark.comp', []), ('rc.comp', 'rc.comp', []), ('rc_sw.comp', 'rc.comp', ['SWRT']), ('atrous.frag', 'atrous.frag', []), ('atrous_refl.frag', 'atrous.frag', ['REFL']),
  ('clu_cull.comp', 'clu_cull.comp', []),
  ('gpart.comp', 'gpart.comp', []), ('gpart_bb.vert', 'gpart_bb.vert', []), ('gpart_bb.frag', 'gpart_bb.frag', []), ('gpart_mesh.vert', 'gpart_mesh.vert', []),
  ('imgui.vert', 'imgui.vert', []), ('imgui.frag', 'imgui.frag', []),
]
deps = ''.join(open(os.path.join(SRC, f)).read() for f in sorted(os.listdir(SRC)) if f.endswith('.glsl'))
ok = True; blobs = []
for name, src, defs in V:
    body = open(os.path.join(SRC, src)).read()
    text = '#version 460\n#extension GL_GOOGLE_include_directive : require\n' + ''.join('#define %s 1\n' % d for d in defs) + '#line 1\n' + body
    h = hashlib.md5((text + deps).encode()).hexdigest()
    spv = os.path.join(TMP, name + '.spv'); stamp = spv + '.md5'
    if not (os.path.exists(spv) and os.path.exists(stamp) and open(stamp).read() == h):
        tmp = os.path.join(TMP, name + '.glsl'); open(tmp, 'w').write(text)
        r = subprocess.run(['glslangValidator', '-V', '--target-env', 'vulkan1.3', '-S', name.split('.')[-1], '-I' + SRC, '-o', spv, tmp], capture_output=True, text=True)
        if r.returncode != 0:
            ok = False; print('ОШИБКА', name, '\n', r.stdout[-4000:], r.stderr[-1000:]); continue
        open(stamp, 'w').write(h)
    blobs.append((name, open(spv, 'rb').read()))
if not ok: sys.exit(1)
lines = ['// создано tools/shaders.py — не править']
for i, (name, b) in enumerate(blobs):
    words = [int.from_bytes(b[k:k + 4], 'little') for k in range(0, len(b), 4)]
    lines.append('static const uint32_t kSpv%d[%d] = {' % (i, len(words)))
    for k in range(0, len(words), 16): lines.append(','.join('0x%08x' % w for w in words[k:k + 16]) + ',')
    lines.append('};')
lines.append('struct SpvBlob { const char* name; const uint32_t* code; size_t bytes; };')
lines.append('static const SpvBlob kSpv[] = {')
for i, (name, b) in enumerate(blobs): lines.append('  {"%s", kSpv%d, %d},' % (name[:name.rfind('.')] if False else name, i, len(b)))
lines.append('};')
new = '\n'.join(lines) + '\n'
if not os.path.exists(OUT) or open(OUT).read() != new: open(OUT, 'w').write(new)
print('шейдеры: готово (%d)' % len(blobs))
