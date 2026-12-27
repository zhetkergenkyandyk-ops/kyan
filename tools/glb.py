"""Минимальный писатель glTF 2.0 (.glb): позиции, нормали, UV, цвета вершин, PBR-материалы.
Текстуры подключаются по относительному пути, чтобы движок загружал каждую один раз."""
import json
import struct

import numpy as np


class Glb:
    def __init__(self):
        self.bin = bytearray()
        self.views, self.accessors, self.materials, self.images, self.textures = [], [], [], [], []
        self.prims = []
        self._mat = {}
        self._img = {}

    def _view(self, data, target):
        while len(self.bin) % 4:
            self.bin.append(0)
        self.views.append({'buffer': 0, 'byteOffset': len(self.bin), 'byteLength': len(data), 'target': target})
        self.bin += data
        return len(self.views) - 1

    def _acc(self, arr, ctype, atype, target=34962, bounds=False):
        a = {'bufferView': self._view(arr.tobytes(), target), 'componentType': ctype, 'count': len(arr), 'type': atype}
        if bounds:
            a['min'] = arr.min(axis=0).tolist()
            a['max'] = arr.max(axis=0).tolist()
        self.accessors.append(a)
        return len(self.accessors) - 1

    def _texture(self, uri):
        if uri not in self._img:
            self.images.append({'uri': uri})
            self.textures.append({'source': len(self.images) - 1, 'sampler': 0})
            self._img[uri] = len(self.textures) - 1
        return self._img[uri]

    def material(self, color=(1, 1, 1), metal=0.0, rough=0.8, emissive=None, strength=1.0,
                 tex=None, normal=None, double=False, alpha=1.0):
        key = (color, metal, rough, emissive, strength, tex, normal, double, alpha)
        if key in self._mat:
            return self._mat[key]
        m = {'pbrMetallicRoughness': {'baseColorFactor': [*color, alpha], 'metallicFactor': metal, 'roughnessFactor': rough}}
        if tex:
            m['pbrMetallicRoughness']['baseColorTexture'] = {'index': self._texture(tex)}
        if normal:
            m['normalTexture'] = {'index': self._texture(normal)}
        if emissive:
            m['emissiveFactor'] = list(emissive)
            if strength != 1.0:
                m['extensions'] = {'KHR_materials_emissive_strength': {'emissiveStrength': strength}}
        if double:
            m['doubleSided'] = True
        if alpha < 1:
            m['alphaMode'] = 'BLEND'
        self.materials.append(m)
        self._mat[key] = len(self.materials) - 1
        return self._mat[key]

    def add(self, verts, faces, normals, mat, colors=None, uvs=None):
        verts = np.asarray(verts, np.float32)
        normals = np.asarray(normals, np.float32)
        faces = np.asarray(faces, np.uint32).reshape(-1)
        if len(faces) == 0:
            return
        attrs = {'POSITION': self._acc(verts, 5126, 'VEC3', bounds=True), 'NORMAL': self._acc(normals, 5126, 'VEC3')}
        if colors is not None:
            c = np.asarray(colors, np.float32)
            attrs['COLOR_0'] = self._acc(c, 5126, 'VEC3')
        if uvs is not None:
            attrs['TEXCOORD_0'] = self._acc(np.asarray(uvs, np.float32), 5126, 'VEC2')
        idx = self._acc(faces, 5125, 'SCALAR', target=34963)
        self.prims.append({'attributes': attrs, 'indices': idx, 'material': mat})

    def save(self, path):
        doc = {
            'asset': {'version': '2.0', 'generator': 'miko-jungle'},
            'scene': 0, 'scenes': [{'nodes': [0]}], 'nodes': [{'mesh': 0}],
            'meshes': [{'primitives': self.prims}], 'materials': self.materials,
            'accessors': self.accessors, 'bufferViews': self.views, 'buffers': [{'byteLength': len(self.bin)}],
        }
        if self.images:
            doc['images'] = self.images
            doc['textures'] = self.textures
            doc['samplers'] = [{'magFilter': 9729, 'minFilter': 9987, 'wrapS': 10497, 'wrapT': 10497}]
        if any('extensions' in m for m in self.materials):
            doc['extensionsUsed'] = ['KHR_materials_emissive_strength']
        j = json.dumps(doc, separators=(',', ':')).encode()
        j += b' ' * (-len(j) % 4)
        b = bytes(self.bin) + b'\0' * (-len(self.bin) % 4)
        with open(path, 'wb') as f:
            f.write(struct.pack('<III', 0x46546C67, 2, 12 + 8 + len(j) + 8 + len(b)))
            f.write(struct.pack('<II', len(j), 0x4E4F534A) + j)
            f.write(struct.pack('<II', len(b), 0x004E4942) + b)


def srgb(hexcolor):
    """'#rrggbb' → линейный цвет, которого ждёт glTF."""
    h = hexcolor.lstrip('#')
    c = [int(h[i:i + 2], 16) / 255 for i in (0, 2, 4)]
    return tuple(v / 12.92 if v <= 0.04045 else ((v + 0.055) / 1.055) ** 2.4 for v in c)
