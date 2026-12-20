# Генератор сцен Quanta (.tscn, формат quanta_scene format=1)
import math

def fmt(v):
    if isinstance(v, bool): return 'true' if v else 'false'
    if isinstance(v, int): return str(v)
    if isinstance(v, float): return repr(round(v, 6))
    if isinstance(v, str): return '"' + v.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n') + '"'
    if isinstance(v, tuple) and len(v) == 2 and v[0] == 'c': c = v[1]; c = list(c) + [1.0] * (4 - len(c)); return 'Color(%s)' % ', '.join(repr(round(float(x), 5)) for x in c)
    if isinstance(v, (list, tuple)):
        if len(v) == 2: return 'Vector2(%s)' % ', '.join(repr(round(float(x), 5)) for x in v)
        if len(v) == 3: return 'Vector3(%s)' % ', '.join(repr(round(float(x), 5)) for x in v)
        if len(v) == 4: return 'Color(%s)' % ', '.join(repr(round(float(x), 5)) for x in v)
    raise ValueError(repr(v))

def C(*c): return ('c', c)

class N:
    def __init__(self, name, type, **props):
        self.name = name; self.type = type; self.groups = list(props.pop('groups', [])); self.script = props.pop('script', None); self.props = props; self.children = []; self.svars = {}; self.instance = None
    def add(self, child): self.children.append(child); return child
    def __call__(self, name, type, **props): return self.add(N(name, type, **props))

def save(root, path):
    out = ['[quanta_scene format=1]', '']
    def w(n, parent):
        hdr = '[node name=%s' % fmt(n.name)
        if n.instance: hdr += ' instance=%s' % fmt(n.instance)
        else: hdr += ' type=%s' % fmt(n.type)
        if parent is not None: hdr += ' parent=%s' % fmt(parent)
        out.append(hdr + ']')
        if n.script: out.append('script = %s' % fmt(n.script))
        for k, v in n.svars.items(): out.append('script/%s = %s' % (k, fmt(v)))
        if n.groups: out.append('groups = [%s]' % ', '.join(fmt(g) for g in n.groups))
        for k, v in n.props.items(): out.append('%s = %s' % (k, fmt(v)))
        out.append('')
        p = '.' if parent is None else (n.name if parent == '.' else parent + '/' + n.name)
        for c in n.children: w(c, p)
    w(root, None)
    open(path, 'w', encoding='utf-8').write('\n'.join(out))

def model(name, file, **kw):
    return N(name, 'MeshInstance3D', mesh=9, mesh_file=file, **kw)
