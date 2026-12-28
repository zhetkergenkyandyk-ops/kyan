"""Проверочный рендер: собрать зверей из деталей, как это делает игра.
  python preview.py файл.png [клип] [фаза]"""
import sys
import bpy  # noqa: F401
from mathutils import Quaternion, Vector
import lib
import animals as P

W = '#f7f6f1'
LOOKS = [
    [('cat0', None), ('face0', None), ('shirt', '#b9d0e8'), ('collar', W), ('cuffs', W), ('tie', '#35507a'), ('pants', '#3a3f4a'), ('belt', None), ('shoes', '#4a3022')],
    [('bunny0', None), ('face3', None), ('bow', '#e0606e'), ('shirt', '#d99b9b'), ('collar', W), ('cuffs', W), ('skirt', '#40465a'), ('legs', '#efe8e4'), ('shoes', '#7a3038')],
    [('bear0', None), ('face1', None), ('glasses_square', None), ('shirt', '#cfe3d4'), ('collar', W), ('jacket', '#56616f'), ('pants', '#4a4038'), ('shoes', '#2a2422')],
    [('frog0', None), ('face2', None), ('headphones', None), ('tee', '#f3e4b8'), ('arms', '#7ccf6b'), ('vest', '#8a5a44'), ('pants', '#2f3a52'), ('belt', None), ('shoes', '#e4e0d8')],
    [('panda0', None), ('face5', None), ('shirt', '#e8dcf2'), ('collar', W), ('bowtie', '#8a2f34'), ('vest', '#4f6b52'), ('pants', '#5a4a42'), ('shoes', '#2a2422')],
    [('fox0', None), ('face4', None), ('flower', '#f0a0c0'), ('shirt', '#f4f5f2'), ('collar', W), ('jacket', '#7a3f52'), ('skirt', '#2f333d'), ('legs', '#ee7b3d'), ('shoes', '#2a2422')],
]
SECOND = [('penguin0', 'face0'), ('hamster0', 'face5'), ('dog0', 'face1'), ('chick0', 'face0'), ('koala0', 'face4'), ('pig0', 'face3')]


def main():
    out = sys.argv[1]
    clip = sys.argv[2] if len(sys.argv) > 2 else None
    phase = float(sys.argv[3]) if len(sys.argv) > 3 else 0.25
    looks = LOOKS
    if clip == 'species':
        clip = None
        looks = [[(a, None), (f, None), ('tee', '#8fb0cf'), ('arms', None), ('pants', '#3a3f4a'), ('shoes', '#2a2422')] for a, f in SECOND]
        furs = {k + str(i): v[0] for k, _, vs in P.SPECIES for i, v in enumerate(vs)}
        looks = [[(n, furs[l[0][0]] if n == 'arms' else c) for n, c in l] for l in looks]
    lib.reset()
    parts = P.part_list()
    for k, look in enumerate(looks):
        P._parts.clear()
        for name, col in look:
            n0 = len(P._parts)
            parts[name][0]()
            for o, _ in P._parts[n0:]:
                if col:
                    for i, m in enumerate(o.data.materials):
                        if m.name.startswith('tint'):
                            o.data.materials[i] = lib.mat(f'x{col}', col, rough=0.8)
        rig = P.make_armature()
        P.bind(rig)
        rig.location = ((k - 2.5) * 0.62, 0, 0)
        if clip:
            p, props = P.pose(clip, phase)
            rest = {b.name: b.matrix_local.to_3x3() for b in rig.data.bones}
            for pb in rig.pose.bones:
                e = p.get(pb.name, (0, 0, 0))
                q = Quaternion((0, 0, 1), P.D(e[2])) @ Quaternion((0, 1, 0), P.D(e[1])) @ Quaternion((1, 0, 0), P.D(e[0]))
                M = rest[pb.name]
                pb.rotation_mode = 'QUATERNION'
                pb.rotation_quaternion = (M.inverted() @ q.to_matrix() @ M).to_quaternion()
                pb.location = M.inverted() @ Vector(p.get('loc', {}).get(pb.name, (0, 0, 0)))
    lib.setup_render(1600, 660, 24)
    lib.camera((0, 0, 0.78), 3.9, yaw=18 if not clip else 50, pitch=12)
    lib.render(out)


main()
