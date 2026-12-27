"""Проверочный рендер: собрать людей из деталей, как это делает игра.
  python preview.py файл.png [клип] [фаза]"""
import sys
import bpy  # noqa: F401
from mathutils import Vector
import lib
import people as P

LOOKS = [
    ('head0', '#e8b796', ['face0', 'brows0', 'hair_side', 'shirt_m', 'collar_m', 'cuffs_m', 'tie_m', 'pants_m', 'belt_m', 'shoes'],
     {'hair': '#4a2f22', 'shirt': '#e9eef5', 'collar': '#ffffff', 'cuffs': '#f4f4f4', 'tie': '#35507a', 'pants': '#3a3f4a', 'shoes': '#2a2422', 'brows': '#4a2f22'}),
    ('head1', '#f0c8a8', ['face3', 'brows1', 'hair_bob', 'shirt_f', 'collar_f', 'cuffs_f', 'skirt', 'legs', 'belt_f', 'shoes'],
     {'hair': '#8a4a2a', 'shirt': '#c98a8f', 'collar': '#f6f2ee', 'cuffs': '#f6f2ee', 'skirt': '#40465a', 'legs': '#f0c8a8', 'shoes': '#5a3038', 'brows': '#6a3a22'}),
    ('head2', '#b97f5c', ['face1', 'brows2', 'hair_crop', 'beard_full', 'shirt_m', 'collar_m', 'jacket_m', 'pants_m', 'shoes', 'glasses_square'],
     {'hair': '#1f1a1a', 'beard': '#1f1a1a', 'shirt': '#dfe6dc', 'collar': '#ffffff', 'jacket': '#56616f', 'pants': '#4a4038', 'shoes': '#3a2a20', 'brows': '#1f1a1a'}),
    ('head1', '#d9a27c', ['face2', 'brows0', 'hair_ponytail', 'tee_f', 'arms_f', 'vest_f', 'pants_f', 'belt_f', 'shoes', 'headphones'],
     {'hair': '#c9973f', 'tee': '#7fa08a', 'arms': '#d9a27c', 'vest': '#8a5a44', 'pants': '#2f3a52', 'shoes': '#ddd8d0', 'brows': '#9a7230'}),
    ('head0', '#f2cdb0', ['face4', 'brows1', 'hair_curly', 'shirt_m', 'collar_m', 'bowtie_m', 'vest_m', 'pants_m', 'shoes', 'glasses_round'],
     {'hair': '#a8522c', 'shirt': '#f0ead8', 'collar': '#ffffff', 'bowtie': '#8a2f34', 'vest': '#4f6b52', 'pants': '#5a4a3a', 'shoes': '#3a2a20', 'brows': '#8a4022'}),
    ('head2', '#8d5a3c', ['face5', 'brows2', 'hair_long', 'shirt_f', 'collar_f', 'jacket_f', 'skirt', 'legs', 'shoes'],
     {'hair': '#231a18', 'shirt': '#f2e3b8', 'collar': '#ffffff', 'jacket': '#7a3f52', 'skirt': '#2f2f38', 'legs': '#8d5a3c', 'shoes': '#2a2422', 'brows': '#231a18'}),
]


def color_of(part, skin, colors):
    key = part.split('_')[0].rstrip('0123456789')
    if part.startswith('head'):
        return skin
    return colors.get(key)


def main():
    out = sys.argv[1]
    clip = sys.argv[2] if len(sys.argv) > 2 else None
    phase = float(sys.argv[3]) if len(sys.argv) > 3 else 0.25
    lib.reset()
    parts = P.part_list()
    for k, (head, skin, names, colors) in enumerate(LOOKS):
        P._parts.clear()
        groups = []
        for name in [head] + names:
            n0 = len(P._parts)
            parts[name][0]()
            col = color_of(name, skin, colors)
            for o, _ in P._parts[n0:]:
                if col and parts[name][2]:
                    o.data.materials[0] = lib.mat(f'c{col}', col, rough=0.75)
        rig = P.make_armature()
        P.bind(rig)
        rig.location = ((k - 2.5) * 0.56, 0, 0)
        if clip:
            p, props = P.pose(clip, phase)
            rest = {b.name: b.matrix_local.to_3x3() for b in rig.data.bones}
            from mathutils import Quaternion
            for pb in rig.pose.bones:
                e = p.get(pb.name, (0, 0, 0))
                q = Quaternion((0, 0, 1), P.D(e[2])) @ Quaternion((0, 1, 0), P.D(e[1])) @ Quaternion((1, 0, 0), P.D(e[0]))
                M = rest[pb.name]
                pb.rotation_mode = 'QUATERNION'
                pb.rotation_quaternion = (M.inverted() @ q.to_matrix() @ M).to_quaternion()
                pb.location = M.inverted() @ Vector(p.get('loc', {}).get(pb.name, (0, 0, 0)))
    lib.setup_render(1400, 620, 24)
    lib.camera((0, 0, 0.72), 3.5, yaw=18 if not clip else 50, pitch=12)
    lib.render(out)


main()
