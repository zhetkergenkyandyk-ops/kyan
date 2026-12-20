#!/usr/bin/env python3
"""Собственный набор иконок редактора Quanta → src/editor/gen_icons.inc.

Все иконки нарисованы здесь же, кодом (SVG 24×24, линии со скруглёнными концами и лёгкая заливка),
цвет — по категории: 3D — бирюзовый, физика — оранжевый, свет и окружение — жёлтый,
интерфейс игры — фиолетовый, звук и эффекты — розовый, скрипты — зелёный, файлы — голубой.

Запуск: python3 tools/make_icons.py   (нужны cairosvg и Pillow)"""
import io, math, os
from PIL import Image
import cairosvg

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'src', 'editor', 'gen_icons.inc')

COL = {
    'ui': '#d3deeb', 'n3d': '#45d3f2', 'phys': '#ffa24a', 'light': '#ffd25e', 'gui': '#b993ff',
    'audio': '#ff7ec0', 'script': '#6fe3a0', 'res': '#8fb6ff', 'node': '#c3cedc', 'ok': '#5ee08f',
    'err': '#ff6b6b', 'warn': '#ffc24d', 'play': '#62e39b',
}

# ---------- примитивы (координаты в сетке 24×24) ----------
def P(d, fill=False, dash=None, w=None):
    s = '<path d="%s" fill="%s" stroke="{C}"' % (d, '{F}' if fill else 'none')
    if dash: s += ' stroke-dasharray="%s"' % dash
    if w: s += ' stroke-width="%s"' % w
    return s + '/>'
def Pf(d): return '<path d="%s" fill="{C}" stroke="none"/>' % d   # сплошная заливка
def C(cx, cy, r, fill=False, dash=None):
    s = '<circle cx="%g" cy="%g" r="%g" fill="%s" stroke="{C}"' % (cx, cy, r, '{F}' if fill else 'none')
    if dash: s += ' stroke-dasharray="%s"' % dash
    return s + '/>'
def Cf(cx, cy, r, col='{C}'): return '<circle cx="%g" cy="%g" r="%g" fill="%s" stroke="none"/>' % (cx, cy, r, col)
def R(x, y, w, h, rx=2, fill=False, dash=None):
    s = '<rect x="%g" y="%g" width="%g" height="%g" rx="%g" fill="%s" stroke="{C}"' % (x, y, w, h, rx, '{F}' if fill else 'none')
    if dash: s += ' stroke-dasharray="%s"' % dash
    return s + '/>'
def Rf(x, y, w, h, rx=2, col='{C}'): return '<rect x="%g" y="%g" width="%g" height="%g" rx="%g" fill="%s" stroke="none"/>' % (x, y, w, h, rx, col)
def L(x1, y1, x2, y2): return '<path d="M%g %gL%g %g" fill="none" stroke="{C}"/>' % (x1, y1, x2, y2)
def E(cx, cy, rx, ry, fill=False, dash=None):
    s = '<ellipse cx="%g" cy="%g" rx="%g" ry="%g" fill="%s" stroke="{C}"' % (cx, cy, rx, ry, '{F}' if fill else 'none')
    if dash: s += ' stroke-dasharray="%s"' % dash
    return s + '/>'

def star(cx, cy, ro, ri, n=5, rot=-90):
    pts = []
    for i in range(n * 2):
        a = math.radians(rot + i * 180 / n); r = ro if i % 2 == 0 else ri
        pts.append('%.2f %.2f' % (cx + r * math.cos(a), cy + r * math.sin(a)))
    return 'M' + 'L'.join(pts) + 'Z'
def gear(cx, cy, ro, ri, n=8):
    pts = []
    for i in range(n * 4):
        a = math.radians(i * 360 / (n * 4)); r = ro if (i % 4) in (1, 2) else ri
        pts.append('%.2f %.2f' % (cx + r * math.cos(a), cy + r * math.sin(a)))
    return 'M' + 'L'.join(pts) + 'Z'
def arrow_head(x, y, ang, s=3.2):   # «галочка» наконечника в точке (x, y), направление ang (градусы)
    a = math.radians(ang); l = math.radians(ang + 150); r = math.radians(ang - 150)
    return P('M%.2f %.2fL%.2f %.2fL%.2f %.2f' % (x + s * math.cos(l), y + s * math.sin(l), x, y, x + s * math.cos(r), y + s * math.sin(r)))

CUBE = 'M12 3l8 4.5v9L12 21l-8-4.5v-9z'
CUBE_IN = ['M4 7.5l8 4.5 8-4.5', 'M12 12v9']
EYE = 'M2.5 12c2.6-4.2 5.8-6.3 9.5-6.3s6.9 2.1 9.5 6.3c-2.6 4.2-5.8 6.3-9.5 6.3S5.1 16.2 2.5 12z'
PAGE = 'M6 3h8l5 5v12a1 1 0 0 1-1 1H6a1 1 0 0 1-1-1V4a1 1 0 0 1 1-1z'
FOLDER = 'M3 7.5A2.5 2.5 0 0 1 5.5 5H9l2.2 2.2h7.3A2.5 2.5 0 0 1 21 9.7v7.8a2.5 2.5 0 0 1-2.5 2.5h-13A2.5 2.5 0 0 1 3 17.5z'
BULB = 'M12 3a6 6 0 0 0-3.6 10.8c.7.6 1.1 1.3 1.1 2.1V17h5v-1.1c0-.8.4-1.5 1.1-2.1A6 6 0 0 0 12 3z'
SPEAKER = 'M4 9.5h3.5L12.5 5.5v13l-5-4H4z'

def badge(body, col, kind):   # маленький значок в правом нижнем углу (плюс / минус)
    s = body + Cf(18, 18, 5, '#101826') + '<g stroke="%s">' % col
    s += '<path d="M18 15.5v5M15.5 18h5" fill="none"/>' if kind == '+' else '<path d="M15.5 18h5" fill="none"/>'
    return s + '</g>'

# ---------- иконки: имя → (категория, тело) ----------
I = {}
def ic(name, cat, *parts): I[name] = (cat, ''.join(parts))

# действия и интерфейс редактора
ic('Add', 'ui', L(12, 5, 12, 19), L(5, 12, 19, 12))
ic('Close', 'ui', L(6.5, 6.5, 17.5, 17.5), L(17.5, 6.5, 6.5, 17.5))
ic('ArrowDown', 'ui', P('M7 9.5l5 5 5-5'))
ic('ArrowRight', 'ui', P('M9.5 7l5 5-5 5'))
ic('Back', 'ui', P('M14.5 6l-6 6 6 6'))
ic('ActionCopy', 'ui', R(8.5, 8.5, 11.5, 11.5, 2.5, True), P('M15.5 4.5H6.5a2 2 0 0 0-2 2v9'))
ic('ActionCut', 'ui', C(6.5, 17.5, 2.8), C(17.5, 17.5, 2.8), P('M8.4 15.4L17 4'), P('M15.6 15.4L7 4'))
ic('ActionPaste', 'ui', R(5, 5, 14, 16, 2.5, True), Rf(9, 3, 6, 4, 1.5), L(8.5, 12, 15.5, 12), L(8.5, 16, 13, 16))
ic('Duplicate', 'ui', R(9, 9, 11, 11, 2.5, True), P('M5 15V6a1 1 0 0 1 1-1h9'), L(14.5, 12, 14.5, 17), L(12, 14.5, 17, 14.5))
ic('Edit', 'ui', P('M4.5 19.5l.9-4.1L15.8 5a1.8 1.8 0 0 1 2.6 0l.6.6a1.8 1.8 0 0 1 0 2.6L8.6 18.6z', True), L(13.8, 7, 17, 10.2))
ic('Clear', 'ui', P('M14.2 4.3l5.5 5.5-8.4 8.4H6.8L4 15.4z', True), L(9.2, 9.3, 14.7, 14.8), L(12, 20, 20, 20))
ic('Remove', 'err', L(4, 7, 20, 7), P('M9 7V4.5h6V7'), P('M6 7l1 12.5a1.5 1.5 0 0 0 1.5 1.5h7a1.5 1.5 0 0 0 1.5-1.5L18 7', True), L(10, 11, 10, 17), L(14, 11, 14, 17))
ic('Globe', 'ui', C(12, 12, 8.5, True), P('M3.5 12h17'), P('M12 3.5c-3 3-3 14 0 17M12 3.5c3 3 3 14 0 17'))
ic('Search', 'ui', C(10.5, 10.5, 6, True), L(15, 15, 20, 20))
ic('ZoomMore', 'ui', C(10.5, 10.5, 6, True), L(15, 15, 20, 20), L(10.5, 8, 10.5, 13), L(8, 10.5, 13, 10.5))
ic('ZoomLess', 'ui', C(10.5, 10.5, 6, True), L(15, 15, 20, 20), L(8, 10.5, 13, 10.5))
ic('Help', 'ui', C(12, 12, 9, True), P('M9.6 9.6a2.5 2.5 0 1 1 3.4 2.3c-.6.3-1 .9-1 1.6v.6'), Cf(12, 17.2, 1.2))
ic('Info', 'ui', C(12, 12, 9, True), L(12, 11, 12, 16.5), Cf(12, 7.8, 1.25))
ic('History', 'ui', P('M4 12a8 8 0 1 0 2.4-5.7'), P('M4 4.5V8.5h4'), P('M12 8v4.2l2.8 1.8'))
ic('Reload', 'ui', P('M19.5 12a7.5 7.5 0 1 1-2.2-5.3'), P('M19.5 4.5v4.5H15'))
ic('RotateLeft', 'ui', P('M5 12a7 7 0 1 0 2.1-5'), P('M4.5 4v4.5H9'))
ic('RotateRight', 'ui', P('M19 12a7 7 0 1 1-2.1-5'), P('M19.5 4v4.5H15'))
ic('Visible', 'ui', P(EYE, True), Cf(12, 12, 3.2))
ic('Hidden', 'ui', P(EYE), L(4, 4, 20, 20))
ic('GuiTabMenu', 'ui', Cf(12, 5.5, 1.8), Cf(12, 12, 1.8), Cf(12, 18.5, 1.8))
ic('ExternalLink', 'ui', P('M14 4h6v6'), L(20, 4, 11, 13), P('M18 14v5a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V7a1 1 0 0 1 1-1h5'))
ic('Favorites', 'warn', P(star(12, 12.5, 9, 4), True))
ic('Key', 'ui', C(8, 15.5, 4, True), P('M10.9 12.6L19 4.5'), P('M16 7.5l2.2 2.2'), P('M13.8 9.7l1.8 1.8'))
ic('Keyboard', 'ui', R(2.5, 6, 19, 12.5, 2.5, True), Cf(6.5, 10, 1), Cf(10, 10, 1), Cf(13.5, 10, 1), Cf(17.5, 10, 1), L(7.5, 14.5, 16.5, 14.5))
ic('Grid', 'ui', R(4, 4, 16, 16, 2.5), L(9.3, 4, 9.3, 20), L(14.7, 4, 14.7, 20), L(4, 9.3, 20, 9.3), L(4, 14.7, 20, 14.7))
ic('Groups', 'ui', P('M3.5 11.5V4.5a1 1 0 0 1 1-1h7l9 9-8 8z', True), Cf(8, 8, 1.6))
ic('Panels2', 'ui', R(3, 4.5, 18, 15, 2.5, True), L(11, 4.5, 11, 19.5))
ic('ListSelect', 'ui', P('M4 7.5l1.8 1.8 3-3'), L(12, 8, 20, 8), P('M4 15.5l1.8 1.8 3-3'), L(12, 16, 20, 16))
ic('FileList', 'ui', Cf(5, 6.5, 1.4), L(9, 6.5, 20, 6.5), Cf(5, 12, 1.4), L(9, 12, 20, 12), Cf(5, 17.5, 1.4), L(9, 17.5, 20, 17.5))
ic('FileThumbnail', 'ui', R(4, 4, 7, 7, 2, True), R(13, 4, 7, 7, 2, True), R(4, 13, 7, 7, 2, True), R(13, 13, 7, 7, 2, True))
ic('Ruler', 'ui', P('M3.5 15.5l12-12 5 5-12 12z', True), L(7.5, 11.5, 9.5, 13.5), L(10.5, 8.5, 12, 10), L(13.5, 5.5, 15.5, 7.5))
ic('Snap', 'ui', P('M5 4h4.5v8a2.5 2.5 0 0 0 5 0V4H19v8a7 7 0 0 1-14 0z', True), L(5, 8, 9.5, 8), L(14.5, 8, 19, 8))
ic('SnapGrid', 'ui', Cf(5, 5, 1.2), Cf(12, 5, 1.2), Cf(19, 5, 1.2), Cf(5, 12, 1.2), Cf(19, 12, 1.2), Cf(5, 19, 1.2), Cf(12, 19, 1.2), Cf(19, 19, 1.2),
   C(12, 12, 3.5, True), L(12, 8.5, 12, 6.5), L(12, 15.5, 12, 17.5))
ic('SnapSurface', 'ui', L(3, 20.5, 21, 20.5), R(8, 12, 8, 8, 1.8, True), L(12, 3, 12, 8.5), P('M9.5 6.2L12 8.7l2.5-2.5'))
ic('Tools', 'ui', P(gear(12, 12, 9, 6.6, 8), True), C(12, 12, 2.6))
ic('Debug', 'ui', R(8, 8, 8, 12.5, 4, True), L(8, 11.5, 4.5, 10), L(16, 11.5, 19.5, 10), L(8, 15.5, 4.5, 16.5), L(16, 15.5, 19.5, 16.5),
   P('M10 8.3L8.5 5'), P('M14 8.3L15.5 5'), L(12, 11, 12, 20))
ic('Color', 'ui', P('M12 3a9 9 0 1 0 0 18c1.4 0 2-1 2-2s-.9-1.5-.9-2.5 1-1.5 2-1.5h2.4A3.5 3.5 0 0 0 21 11.5C21 6.7 17 3 12 3z', True),
   Cf(7.5, 11, 1.6, '#ff6b6b'), Cf(10, 7, 1.6, '#ffd25e'), Cf(14.5, 7, 1.6, '#45d3f2'), Cf(17, 11, 1.6, '#b993ff'))
ic('Load', 'ui', P(FOLDER, True), L(12, 10, 12, 16.5), P('M9.5 12.5L12 10l2.5 2.5'))
ic('Save', 'ui', P('M5 4h11l4 4v11a1 1 0 0 1-1 1H5a1 1 0 0 1-1-1V5a1 1 0 0 1 1-1z', True), R(8, 13, 8, 7, 1), P('M8 4v4h6.5V4'))
ic('New', 'ui', P(PAGE, True), P('M14 3v5h5'), L(12, 11, 12, 17), L(9, 14, 15, 14))
ic('Instance', 'res', P('M10 14a4 4 0 0 0 5.7 0l3-3A4 4 0 0 0 13 5.3l-1 1'), P('M14 10a4 4 0 0 0-5.7 0l-3 3a4 4 0 0 0 5.7 5.7l1-1'))
ic('InstanceOptions', 'res', R(4, 9, 11, 11, 2.5, True), P('M9 5.5a1.5 1.5 0 0 1 1.5-1.5H18.5A1.5 1.5 0 0 1 20 5.5v8a1.5 1.5 0 0 1-1.5 1.5'), Cf(7.5, 14.5, 1), Cf(11.5, 14.5, 1))
ic('Reparent', 'ui', C(6, 5, 2.2, True), P('M6 7.2v4.8a4 4 0 0 0 4 4h8.5'), P('M15.5 13l3 3-3 3'))
ic('NewRoot', 'node', R(8, 3, 8, 6, 2, True), P('M12 9v3.5M6 17v-2.5a2 2 0 0 1 2-2h8a2 2 0 0 1 2 2V17'), C(6, 19, 2), C(18, 19, 2))
ic('Object', 'node', P('M12 3l9 9-9 9-9-9z', True))
ic('MiniObject', 'node', P('M12 6l6 6-6 6-6-6z', True))
ic('MemberMethod', 'script', P('M9 5c-3.5 3.5-3.5 10.5 0 14'), P('M15 5c3.5 3.5 3.5 10.5 0 14'), Cf(12, 12, 1.8))
ic('MemberProperty', 'gui', L(4, 8, 20, 8), L(4, 16, 20, 16), C(9, 8, 2.4, True), C(15, 16, 2.4, True))
ic('MemberSignal', 'phys', Cf(6, 12, 2.2), P('M10 8.5a5 5 0 0 1 0 7'), P('M13.5 5.5a9.5 9.5 0 0 1 0 13'))
ic('Signal', 'phys', Cf(5.5, 12, 2.2), P('M9.5 8.5a5 5 0 0 1 0 7'), P('M13 5.5a9.5 9.5 0 0 1 0 13'), P('M17 9l3 3-3 3'))
ic('Signals', 'phys', Cf(5, 12, 2.2), P('M9 8.5a5 5 0 0 1 0 7'), P('M12.5 5.5a9.5 9.5 0 0 1 0 13'), P('M16.5 3a13 13 0 0 1 0 18'))
ic('Slot', 'script', C(16.5, 12, 4.5, True), L(3, 12, 11, 12), P('M8.5 9l3 3-3 3'))
ic('Vector2', 'ui', P('M5 4.5V19h14.5'), arrow_head(5, 4.5, -90), arrow_head(19.5, 19, 0), Cf(5, 19, 1.6))
ic('Vector3', 'ui', P('M12 13V3.5'), P('M12 13l8 5'), P('M12 13l-8 5'), arrow_head(12, 3.5, -90), arrow_head(20, 18, 32), arrow_head(4, 18, 148))
ic('View2D', 'ui', P('M4 4v16h16'), R(8.5, 6.5, 9, 9, 2, True))
ic('View3D', 'ui', P(CUBE), *[P(d) for d in CUBE_IN])
ic('StatusError', 'err', Cf(12, 12, 9.5), '<path d="M8.6 8.6l6.8 6.8M15.4 8.6l-6.8 6.8" stroke="#101826" fill="none"/>')
ic('StatusSuccess', 'ok', Cf(12, 12, 9.5), '<path d="M7.5 12.3l3 3 6-6.3" stroke="#101826" fill="none"/>')
ic('StatusWarning', 'warn', Pf('M10.3 4.2a2 2 0 0 1 3.4 0l7.6 13.2a2 2 0 0 1-1.7 3H4.4a2 2 0 0 1-1.7-3z'),
   '<path d="M12 9v5" stroke="#101826" fill="none"/>', Cf(12, 17, 1.2, '#101826'))
# запуск
ic('Play', 'play', P('M7.5 5.2v13.6a1 1 0 0 0 1.5.9l10.6-6.8a1 1 0 0 0 0-1.7L9 4.3a1 1 0 0 0-1.5.9z', True))
ic('PlayScene', 'play', R(3, 4, 18, 16, 3), P('M10 8.5v7l5.8-3.5z', True))
ic('PlayCustom', 'play', P('M5 5.5v9l7.5-4.5z', True), L(14.5, 15, 20, 15), L(9, 19, 20, 19))
ic('PlayStart', 'play', L(5.5, 5, 5.5, 19), P('M9.5 5.5v13l10-6.5z', True))
ic('Pause', 'ui', Rf(6, 5, 4, 14, 1.5), Rf(14, 5, 4, 14, 1.5))
ic('Stop', 'ui', Rf(6, 6, 12, 12, 2.5))
# инструменты вьюпорта
ic('ToolSelect', 'ui', P('M5.5 3.5l13 6.5-5.6 1.9-2 5.7z', True), L(12.9, 11.9, 18, 17))
ic('ToolMove', 'ui', L(12, 3.5, 12, 20.5), L(3.5, 12, 20.5, 12), arrow_head(12, 3.5, -90), arrow_head(12, 20.5, 90), arrow_head(3.5, 12, 180), arrow_head(20.5, 12, 0))
ic('ToolRotate', 'ui', P('M19.5 12a7.5 7.5 0 1 1-2.2-5.3'), P('M19.5 4.5v4.5H15'), Cf(12, 12, 2))
ic('ToolScale', 'ui', R(3.5, 11.5, 9, 9, 1.8, True), L(10.5, 13.5, 20, 4), P('M14 4h6v6'))
ic('Filesystem', 'ui', P('M5.5 4v14.5H10'), L(5.5, 8.5, 10, 8.5), R(11, 6, 9, 5, 1.5, True), R(11, 16, 9, 5, 1.5, True))
ic('Light', 'light', P(BULB, True), L(9.5, 19.5, 14.5, 19.5))
# файлы и ресурсы
ic('File', 'res', P(PAGE, True), P('M14 3v5h5'))
ic('TextFile', 'res', P(PAGE, True), P('M14 3v5h5'), L(8.5, 12, 15.5, 12), L(8.5, 15.5, 15.5, 15.5), L(8.5, 19, 12.5, 19))
ic('Folder', 'node', P(FOLDER, True))
ic('PackedScene', 'res', P('M12 3.5l8.5 4.5-8.5 4.5L3.5 8z', True), P('M3.5 12l8.5 4.5 8.5-4.5'), P('M3.5 16l8.5 4.5 8.5-4.5'))
ic('Script', 'script', R(4, 3, 16, 18, 3, True), P('M10 9.5l-3 3 3 3'), P('M14 9.5l3 3-3 3'))
ic('ScriptCreate', 'script', badge(R(3, 3, 14, 16, 3, True) + P('M8.5 8.5l-2.5 2.5 2.5 2.5') + P('M11.5 8.5l2.5 2.5-2.5 2.5'), COL['script'], '+'))
ic('ScriptRemove', 'script', badge(R(3, 3, 14, 16, 3, True) + P('M8.5 8.5l-2.5 2.5 2.5 2.5') + P('M11.5 8.5l2.5 2.5-2.5 2.5'), COL['err'], '-'))
ic('ImageTexture', 'res', R(3, 4.5, 18, 15, 2.5, True), P('M3.5 17l5-5 4 4 2.5-2.5 5.5 5'), Cf(16, 9, 1.8))
ic('Mesh', 'n3d', P('M12 3.5l8.5 15h-17z', True), P('M7.75 11h8.5'), P('M12 3.5l-4.25 7.5L12 18.5l4.25-7.5z'))
ic('Environment', 'light', P('M2.5 19.5l6.5-8.5 4 5 3-3.5 5.5 7z', True), C(17, 7, 2.4))
ic('ProceduralSky', 'light', P('M7.5 15a4.5 4.5 0 0 1 9 0'), L(3, 15, 21, 15), L(12, 6, 12, 8), L(5.6, 8.6, 7, 10), L(18.4, 8.6, 17, 10), L(5, 19, 19, 19))
# узлы: общие
ic('Node', 'node', R(5, 5, 14, 14, 4.5), Cf(12, 12, 2.2))
ic('Timer', 'node', C(12, 13.5, 7, True), L(12, 13.5, 12, 9.5), L(10, 3.5, 14, 3.5), L(17.5, 7, 19, 5.5))
ic('AnimationPlayer', 'audio', L(3, 12, 21, 12), P('M6.5 8.5l3 3.5-3 3.5-3-3.5z', True), P('M17.5 8.5l3 3.5-3 3.5-3-3.5z', True), P('M12 6.5l4 5.5-4 5.5-4-5.5z', True))
# 3D
ic('Node3D', 'n3d', P('M12 13V4'), P('M12 13l7.5 4.5'), P('M12 13l-7.5 4.5'), Cf(12, 13, 2.4))
ic('MeshInstance3D', 'n3d', P(CUBE, True), *[P(d) for d in CUBE_IN], Pf('M12 12l8-4.5v9L12 21z').replace('fill="{C}"', 'fill="{C}" fill-opacity=".45"'))
ic('Camera3D', 'n3d', R(3, 7, 18, 13, 3, True), C(12, 13.5, 3.5), P('M8.5 7l1.5-3h4l1.5 3'))
ic('Marker3D', 'n3d', P('M12 21s-6.5-6.6-6.5-11.2a6.5 6.5 0 0 1 13 0C18.5 14.4 12 21 12 21z', True), C(12, 9.8, 2.2))
ic('DirectionalLight3D', 'light', C(12, 8, 3.5, True), L(12, 1.8, 12, 2.8), L(6, 8, 5, 8), L(18, 8, 19, 8), L(7.7, 3.7, 7, 3), L(16.3, 3.7, 17, 3),
   L(7.5, 14.5, 6, 21), L(12, 14.5, 12, 21), L(16.5, 14.5, 18, 21))
ic('OmniLight3D', 'light', P(BULB, True), L(9.5, 19.5, 14.5, 19.5), L(10.5, 22, 13.5, 22))
ic('SpotLight3D', 'light', C(12, 5.5, 2.8, True), P('M9.6 7.2L4.5 19'), P('M14.4 7.2L19.5 19'), E(12, 19, 7.5, 2.2, True))
ic('RectLight3D', 'light', R(4, 3.5, 16, 8, 1.6, True), L(7, 15, 5.5, 20.5), L(12, 15, 12, 20.5), L(17, 15, 18.5, 20.5))
ic('WorldEnvironment', 'light', C(12, 12, 9, True), E(12, 12, 4, 9), L(3, 12, 21, 12), P('M4.5 7.5h15M4.5 16.5h15'))
# физика
ic('StaticBody3D', 'phys', R(5, 4, 14, 11, 2.5, True), L(3, 19, 21, 19), L(6, 19, 4, 21.5), L(10, 19, 8, 21.5), L(14, 19, 12, 21.5), L(18, 19, 16, 21.5))
ic('RigidBody3D', 'phys', C(14.5, 12, 6.5, True), P('M14.5 8a4 4 0 0 1 4 4'), L(2.5, 9, 6, 9), L(1.8, 12.5, 5.5, 12.5), L(3, 16, 6.5, 16))
ic('CharacterBody3D', 'phys', R(7.5, 2.5, 9, 19, 4.5, True), Cf(10.3, 8, 1.1), Cf(13.7, 8, 1.1), L(10, 12, 14, 12))
ic('CollisionShape3D', 'phys', P(CUBE, False, '2.4 2'), P(CUBE_IN[0], False, '2.4 2'), P(CUBE_IN[1], False, '2.4 2'))
ic('Area3D', 'phys', R(3.5, 3.5, 17, 17, 4, True, '3 2.4'), Cf(12, 12, 2.4), P('M12 4.5v3.5M12 16v3.5M4.5 12H8M16 12h3.5'))
ic('RayCast3D', 'phys', Cf(5, 19, 2.2), L(5, 19, 16.5, 7.5), P('M12.5 7h4.5v4.5'), L(18, 3, 21, 6), L(21, 3, 18, 6))
# интерфейс игры
ic('Control', 'gui', R(3, 5, 18, 14, 3, True), L(7, 10, 13, 10), L(7, 14, 17, 14))
ic('Label', 'gui', P('M5 6.5V5h14v1.5'), L(12, 5, 12, 19), L(9, 19, 15, 19))
ic('Button', 'gui', R(2.5, 7, 19, 10, 5, True), L(8, 12, 16, 12))
ic('ColorRect', 'gui', Rf(4, 5, 16, 14, 2.5), )
ic('ProgressBar', 'gui', R(3, 9, 18, 6, 3), Rf(3, 9, 11, 6, 3))
ic('TextureRect', 'gui', R(3, 4.5, 18, 15, 2.5, True), P('M3.5 17l5-5 4 4 2.5-2.5 5.5 5'), Cf(16, 9, 1.8))
# звук и эффекты
ic('AudioStreamPlayer', 'audio', P(SPEAKER, True), P('M16 9.5a3.5 3.5 0 0 1 0 5'), P('M18.6 6.8a7.3 7.3 0 0 1 0 10.4'))
ic('AudioStreamPlayer3D', 'audio', P('M6 10h2.5L12 7v10l-3.5-3H6z', True), C(12, 12, 9, False, '2.6 2.2'), P('M14.5 10a2.8 2.8 0 0 1 0 4'))
ic('CPUParticles3D', 'audio', P(star(9, 13, 6.5, 2, 4, -90), True), P(star(17.5, 6.5, 3.5, 1.1, 4, -90), True), Cf(18, 17.5, 1.4), Cf(5, 5.5, 1.1))
# заготовки фигур
ic('PrimCube', 'n3d', P(CUBE, True), *[P(d) for d in CUBE_IN])
ic('PrimSphere', 'n3d', C(12, 12, 8.5, True), E(12, 12, 8.5, 3.2), P('M12 3.5a4 8.5 0 0 1 0 17'))
ic('PrimCapsule', 'n3d', R(7, 2.5, 10, 19, 5, True), E(12, 12, 5, 1.8))
ic('PrimCylinder', 'n3d', P('M5 6v12c0 1.7 3.1 3 7 3s7-1.3 7-3V6', True), E(12, 6, 7, 3))
ic('PrimPlane', 'n3d', P('M7 7.5h14l-4 9H3z', True), P('M12 7.5l-2 9M5 12h14'))
ic('PrimTorus', 'n3d', E(12, 12, 9, 5.5, True), E(12, 11.3, 3.8, 1.8))
ic('PrimPrism', 'n3d', P('M8 4l-4.5 15h9L17 8z', True), P('M8 4l9 4M12.5 19L17 8M8 4l4.5 15'))
ic('PrimRock', 'n3d', P('M3.5 18.5l2.2-7.3 4.6-5.2 5.4 1.1 3.6 4.6 1.2 6.8z', True), P('M10.3 6l1.6 6.2 6.7-.7M11.9 12.2l-6.2-1M11.9 12.2L9.5 18.5M11.9 12.2l4.3 6.3'))
# персонажи и растительность
ic('Humanoid3D', 'n3d', Cf(12, 4.6, 2.3), P('M12 7.5v7', True), P('M7.5 11l4.5-2 4.5 2'), P('M9 21l3-6.5 3 6.5'))
ic('Grass3D', 'ok', P('M5 20c0-5 1-8 3.5-11'), P('M9.5 20c0-6 .7-10 2.5-14.5'), P('M14 20c0-4.5 1.5-8 5-10.5'), P('M17.5 20c-.3-3 .2-5.3 1.5-7'), L(3, 20.5, 21, 20.5))
ic('Tree3D', 'ok', P('M12 2.8c3.6 0 6.3 2.8 6.3 6.2 0 3.6-2.8 6.3-6.3 6.3S5.7 12.6 5.7 9c0-3.4 2.7-6.2 6.3-6.2z', True), L(12, 11, 12, 21), L(12, 14, 9.5, 11.5), L(9, 21, 15, 21))
ic('Interact', 'phys', P('M9.5 9.5l10.5 4-4.6 1.6-1.6 4.6z', True), L(15.4, 15.1, 19, 18.7), L(5, 3.5, 6, 6), L(2.8, 8.2, 5.5, 8.8), L(10.2, 2.6, 9.8, 5.3))

# ---- 1.01: новые фигуры ----
ic('PrimCone', 'n3d', P('M12 3L4.5 18c0 1.7 3.4 3 7.5 3s7.5-1.3 7.5-3z', True), E(12, 18, 7.5, 3))
ic('PrimQuad', 'n3d', R(5, 5, 14, 14, 1.5, True), L(5, 5, 19, 19))
ic('PrimRamp', 'n3d', P('M3 19h18V7z', True), P('M3 19l4-3h14'))
ic('PrimStairs', 'n3d', P('M3 20v-4h4.5v-4H12V8h4.5V4H21v16z', True))
ic('PrimTube', 'n3d', P('M4.5 6v12c0 1.7 3.4 3 7.5 3s7.5-1.3 7.5-3V6', True), E(12, 6, 7.5, 3), E(12, 6, 4, 1.5))
ic('PrimArch', 'n3d', P('M3 21V9a9 6 0 0 1 18 0v12h-5v-9a4 3.5 0 0 0-8 0v9z', True))
ic('PrimDome', 'n3d', P('M3 17a9 10 0 0 1 18 0z', True), E(12, 17, 9, 2.4), P('M12 7a3.5 10 0 0 1 0 10'))
ic('PrimGlass', 'res', R(5, 3, 14, 18, 1.5, True), L(8, 10, 11.5, 6.5), L(8, 14.5, 15, 7.5))
ic('PrimWater', 'res', P('M3 9c2-1.6 4-1.6 6 0s4 1.6 6 0 4-1.6 6 0'), P('M3 14c2-1.6 4-1.6 6 0s4 1.6 6 0 4-1.6 6 0'), P('M3 19c2-1.6 4-1.6 6 0s4 1.6 6 0 4-1.6 6 0'))
ic('PrimMirror', 'res', E(12, 10.5, 6.5, 8, True), L(9, 9, 12, 6), L(9.5, 13, 15, 7.5), L(12, 18.5, 12, 21.5), L(8.5, 21.5, 15.5, 21.5))
ic('Terrain3D', 'ok', P('M2.5 19l6-10 3.5 5 3-4 6.5 9z', True), P('M7 11.5l1.5-2.5 1.5 2'))
ic('GPUParticles3D', 'audio', P(star(9, 13, 6.5, 2, 4, -90), True), P(star(17.5, 6.5, 3.5, 1.1, 4, -90), True), R(14.5, 14.5, 6, 6, 1.5))
# ---- 1.01: новые узлы ----
ic('AnimatableBody3D', 'phys', R(3, 12, 18, 5, 1.5, True), L(12, 9.5, 12, 3.5), arrow_head(12, 3.5, -90), L(12, 19.5, 12, 21.5))
ic('ConstantForce3D', 'phys', R(3, 8, 8, 8, 2, True), L(13, 12, 21, 12), arrow_head(21, 12, 0), L(14, 8, 18, 8), L(14, 16, 18, 16))
ic('Label3D', 'n3d', P('M5 6.5V5h14v1.5'), L(12, 5, 12, 16), L(9.5, 16, 14.5, 16), E(12, 19.5, 6, 1.6))
ic('Sprite3D', 'n3d', P('M4 6l9-2.5v15L4 21z', True), P('M5.5 16.5l3-3.5 3 2.5'), Cf(9.8, 8.8, 1.4), L(17, 8, 20.5, 8), arrow_head(20.5, 8, 0))
ic('Rotator3D', 'script', P('M19 12a7 7 0 1 1-2.1-5'), P('M19.5 4v4.5H15'), Cf(12, 12, 2))
ic('Oscillator3D', 'script', L(4, 12, 20, 12), arrow_head(4, 12, 180), arrow_head(20, 12, 0), R(9, 8.5, 6, 7, 1.5, True))
ic('Path3D', 'n3d', P('M4 18c2-9 6-12 8-6s6 3 8-6'), Cf(4, 18, 1.8), Cf(12, 12, 1.8), Cf(20, 6, 1.8))
ic('PathFollow3D', 'script', P('M3 18c3-9 7-11 9-6s5 3 9-6', dash='2 2.4'), R(9, 9.5, 6, 6, 1.5, True))
ic('Follow3D', 'script', C(17, 7, 3, True), P('M3.5 19.5c3-1 7-4 9.5-8.5'), arrow_head(13, 11, -60), Cf(4, 19.5, 1.6))
ic('LookAt3D', 'script', P(EYE, True), Cf(12, 12, 3.2), L(12, 2, 12, 4.5), L(12, 19.5, 12, 22))
ic('SpringArm3D', 'n3d', Cf(4.5, 19.5, 2), P('M6 18l3-3', ), P('M9 15l1.5 1.5L12 12l1.5 1.5L15 9l1.5 1.5', ), R(15.5, 3, 6, 5, 1.5, True))
ic('RemoteTransform3D', 'n3d', R(3, 13, 7, 7, 1.5, True), R(14, 4, 7, 7, 1.5, True), P('M8 11c0-4 2-6 5-6', dash='2 2'), arrow_head(13.5, 5, 0))
ic('Lifetime', 'err', P('M7 3h10M7 21h10M8 3c0 5 8 5 8 9s-8 4-8 9M16 3c0 5-8 5-8 9s8 4 8 9'), Pf('M10 19h4l-2-2.5z'))
ic('Spawner3D', 'phys', C(12, 12, 4, True), C(12, 12, 8.5, False, '2.4 2.4'), L(12, 10, 12, 14), L(10, 12, 14, 12))
# суставы, машины, геймплей (1.1)
ic('Joint3D', 'phys', C(6, 12, 3.2, True), C(18, 12, 3.2, True), L(9.2, 12, 14.8, 12))
ic('PinJoint3D', 'phys', Cf(12, 5, 2.2), L(12, 7, 12, 14), C(12, 17.5, 3.5, True))
ic('HingeJoint3D', 'phys', R(3, 4, 7, 16, 1.5, True), R(14, 4, 7, 16, 1.5, True), C(12, 12, 2.5, True))
ic('SliderJoint3D', 'phys', L(3, 16, 21, 16), L(3, 19, 21, 19), R(8, 6, 8, 7, 1.5, True), P('M4 9.5h3M17 9.5h3'))
ic('ConeTwistJoint3D', 'phys', P('M12 4L5 18M12 4l7 14'), P('M5 18a7 2.5 0 0 0 14 0', True), Cf(12, 4, 2))
ic('FixedJoint3D', 'phys', R(3, 7, 9, 10, 1.5, True), R(12, 7, 9, 10, 1.5, True), L(9, 12, 15, 12), L(12, 9, 12, 15))
ic('SpringJoint3D', 'phys', L(12, 2.5, 12, 5), P('M12 5l4 1.5-8 3 8 3-8 3 4 1.5'), R(8, 17, 8, 4.5, 1.5, True))
ic('Generic6DOFJoint3D', 'phys', C(12, 12, 2.6, True), P('M12 3v5M12 16v5M3 12h5M16 12h5'), P('M5.5 5.5l2.5 2.5M16 16l2.5 2.5'))
ic('VehicleBody3D', 'phys', P('M3 15v-3l2.5-4h9l3.5 4h2v3z', True), C(7.5, 16.5, 2.3, True), C(16.5, 16.5, 2.3, True))
ic('VehicleWheel3D', 'phys', C(12, 12, 8, True), C(12, 12, 3), P('M12 4v5M12 15v5M4 12h5M15 12h5'))
ic('RadialImpulse3D', 'err', Cf(12, 12, 2.8), P('M12 2.5v4M12 17.5v4M2.5 12h4M17.5 12h4M5.3 5.3l2.8 2.8M15.9 15.9l2.8 2.8M18.7 5.3l-2.8 2.8M8.1 15.9l-2.8 2.8'))
ic('CharacterController3D', 'script', C(9, 6, 2.6, True), P('M9 9v6M9 15l-3 5M9 15l3 5M5 11.5h8'), P('M15 8h6M18 5v6'))
ic('VehicleController', 'script', C(12, 12, 8.5, True), C(12, 12, 2.2), P('M3.8 11h6M14.2 11h6M12 14.2v6'))
ic('Health', 'ok', P('M12 20s-7.5-4.6-7.5-10A4.3 4.3 0 0 1 12 7.2 4.3 4.3 0 0 1 19.5 10c0 5.4-7.5 10-7.5 10z', True), P('M12 10.5v5M9.5 13h5'))
ic('DamageZone', 'err', R(3, 13, 18, 7, 2, True), P('M7 13c0-3 2-3.5 1.5-7 2.5 2 3 4 2.5 7M14 13c0-2.5 1.5-3 1-5.5 2 1.5 2.5 3.5 2 5.5'))
ic('Pickup', 'warn', C(12, 12, 7.5, True), C(12, 12, 4.5), L(12, 9.5, 12, 14.5))
ic('Teleporter', 'gui', P('M12 3a5 9 0 1 0 0.01 0z', True), P('M12 7.5a2.5 4.5 0 1 0 0.01 0z'), P('M2.5 12h3M18.5 12h3'))
ic('JumpPad', 'ok', R(3, 17, 18, 3.5, 1.5, True), P('M8 17l2-3-2-3 2-3M14 17l2-3-2-3 2-3'), P('M12 2.5l-2.5 2.5M12 2.5l2.5 2.5M12 2.5v5'))
ic('SceneChanger', 'gui', R(3, 4, 11, 16, 1.5, True), P('M10 12h11M17.5 8.5L21 12l-3.5 3.5'))
ic('Array3D', 'n3d', R(3, 9, 5, 6, 1.2, True), R(9.5, 9, 5, 6, 1.2, True), R(16, 9, 5, 6, 1.2, True))
ic('Scatter3D', 'n3d', R(3.5, 4, 4.5, 4.5, 1.2, True), R(14, 6, 4.5, 4.5, 1.2, True), R(8, 13, 4.5, 4.5, 1.2, True), R(16.5, 15.5, 4, 4, 1.2, True), Cf(5, 18, 1.2))
ic('LightFlicker3D', 'light', P('M12 3c3.5 4 6 6.5 6 10a6 6 0 0 1-12 0c0-2.5 1.5-4 3-5.5.3 2 1 3 2 3.5C11 8 11.5 5.5 12 3z', True))
ic('VisibleOnScreenNotifier3D', 'ui', P('M4 8V4h4M16 4h4v4M20 16v4h-4M8 20H4v-4'), P(EYE), Cf(12, 12, 2.4))
ic('ActionListener', 'script', R(4, 5, 16, 11, 2.5, True), L(8, 10.5, 16, 10.5), P('M9 19.5l3 2 3-2'), L(12, 16, 12, 21))
# 1.2: действие при входе, контрольная точка, возрождение, тряска камеры, надпись-счётчик
ic('TriggerAction', 'gui', R(3, 5, 10, 14, 1.5, True), P('M15 12h6M18.5 9l2.5 3-2.5 3'), C(8, 12, 1.6, True))
ic('Checkpoint', 'ok', L(6, 3.5, 6, 21), P('M6 4.5h11l-2.5 3.5 2.5 3.5H6z', True))
ic('Respawn', 'ok', P('M19 12a7 7 0 1 1-2.1-5'), P('M17.5 3v4.2h-4.2'), C(12, 12, 2.2, True))
ic('CameraShake', 'n3d', R(6, 7, 12, 10, 2.5, True), C(12, 12, 2.5), P('M2.5 8.5l1.5 1.5-1.5 1.5 1.5 1.5-1.5 1.5'), P('M21.5 8.5L20 10l1.5 1.5-1.5 1.5 1.5 1.5'))
ic('VarLabel', 'gui', R(3, 6, 18, 12, 2.5, True), P('M8 10l1.5-1.2V15'), P('M12.5 9.5a1.6 1.6 0 1 1 2.8 1.2L12.5 15h3.6'))
# ---- 1.3: жидкость и газ ----
ic('Fluid3D', 'res', P('M10 3.5C10 3.5 4.5 10 4.5 13.5a5.5 5.5 0 0 0 11 0C15.5 10 10 3.5 10 3.5z', True), P('M17 6.5c1.3-.9 2.7-.9 4 0'), P('M16 10.5c1.7-1.1 3.3-1.1 5 0'), Cf(18.5, 16, 1.3), Cf(20, 19.6, 1))
ic('Panel', 'gui', R(3, 4, 18, 16, 3.5, True), L(3, 8.5, 21, 8.5))
ic('CheckBox', 'gui', R(4, 4, 16, 16, 3, True), P('M8 12.2l3 3 5.5-6'))
ic('Slider', 'gui', L(3, 12, 21, 12), C(10, 12, 3.2, True))
ic('LineEdit', 'gui', R(2.5, 7, 19, 10, 2, True), L(7, 9.5, 7, 14.5), L(5.5, 9.5, 8.5, 9.5), L(5.5, 14.5, 8.5, 14.5))
ic('OptionButton', 'gui', R(2.5, 7, 19, 10, 2.5, True), L(6, 12, 11.5, 12), P('M14.5 10.5l2 2 2-2'))
ic('TextureButton', 'gui', R(3, 5, 18, 14, 5, True), P('M6 16l3.5-3.5 2.8 2.8 1.7-1.7 4 3.5'), Cf(15, 9.5, 1.5))
ic('NinePatchRect', 'gui', R(3, 3, 18, 18, 2, True), L(8, 3, 8, 21), L(16, 3, 16, 21), L(3, 8, 21, 8), L(3, 16, 21, 16))
ic('RadialProgress', 'gui', C(12, 12, 8), P('M12 4a8 8 0 0 1 7.6 10.5', w=3.2))
ic('Separator', 'gui', L(3, 12, 21, 12), L(6, 6.5, 18, 6.5), L(6, 17.5, 18, 17.5))
ic('VBoxContainer', 'gui', R(4, 3, 16, 18, 2.5), Rf(7, 6, 10, 3, 1), Rf(7, 10.5, 10, 3, 1), Rf(7, 15, 10, 3, 1))
ic('HBoxContainer', 'gui', R(3, 4, 18, 16, 2.5), Rf(6, 7, 3, 10, 1), Rf(10.5, 7, 3, 10, 1), Rf(15, 7, 3, 10, 1))
ic('GridContainer', 'gui', R(3, 3, 18, 18, 2.5), Rf(6, 6, 5, 5, 1), Rf(13, 6, 5, 5, 1), Rf(6, 13, 5, 5, 1), Rf(13, 13, 5, 5, 1))
ic('CenterContainer', 'gui', R(3, 3, 18, 18, 2.5), Rf(9, 9, 6, 6, 1.2), L(12, 3, 12, 6), L(12, 18, 12, 21), L(3, 12, 6, 12), L(18, 12, 21, 12))
ic('MarginContainer', 'gui', R(3, 3, 18, 18, 2.5), R(7, 7, 10, 10, 1.5, True, '2 1.8'))

# ---------- крупные значки во вьюпорте: светлый символ на тёмной «таблетке» ----------
def gizmo(body, col):
    return ('<circle cx="12" cy="12" r="11" fill="#0f1828" fill-opacity=".82" stroke="%s" stroke-width="1.4"/>' % col +
            '<g transform="translate(12 12) scale(.66) translate(-12 -12)">%s</g>' % body.replace('fill="{F}"', 'fill="%s" fill-opacity=".45"' % col).replace('{C}', '#ffffff'))
GIZMO = {
    'GizmoLight': (I['OmniLight3D'][1], COL['light']), 'GizmoDirLight': (I['DirectionalLight3D'][1], COL['light']),
    'GizmoSpotLight': (I['SpotLight3D'][1], COL['light']), 'GizmoRectLight': (I['RectLight3D'][1], COL['light']), 'GizmoCamera': (I['Camera3D'][1], COL['n3d']),
    'GizmoListener': (I['AudioStreamPlayer'][1], COL['audio']), 'GizmoParticles': (I['CPUParticles3D'][1], COL['audio']),
}

LOGO = '''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><g fill="none" stroke-width="3.2">
<ellipse cx="32" cy="32" rx="27" ry="10" stroke="#5fb2ff" transform="rotate(30 32 32)"/>
<ellipse cx="32" cy="32" rx="27" ry="10" stroke="#8fd4ff" transform="rotate(-30 32 32)"/>
<ellipse cx="32" cy="32" rx="27" ry="10" stroke="#3f86ff" transform="rotate(90 32 32)"/></g>
<circle cx="32" cy="32" r="7.5" fill="#e8f4ff"/><circle cx="32" cy="32" r="4" fill="#5fb2ff"/></svg>'''

def svg(body, col, sw):
    b = body.replace('fill="{F}"', 'fill="%s" fill-opacity=".22"' % col).replace('{C}', col)
    return ('<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 24 24" fill="none" stroke-width="%s" '
            'stroke-linecap="round" stroke-linejoin="round">%s</svg>' % (sw, b))

def raster(text, size):
    png = cairosvg.svg2png(bytestring=text.encode(), output_width=size, output_height=size)
    return Image.open(io.BytesIO(png)).convert('RGBA')

def pack(items):
    W = 512; x = y = rowh = 0; rects = {}
    for name, im in sorted(items, key=lambda t: (-t[1].height, t[0])):
        if x + im.width > W: x = 0; y += rowh + 1; rowh = 0
        rects[name] = (x, y, im.width, im.height); x += im.width + 1; rowh = max(rowh, im.height)
    H = 1
    while H < y + rowh: H *= 2
    atlas = Image.new('RGBA', (W, H))
    for name, im in items: atlas.paste(im, rects[name][:2])
    return atlas, rects

def c_bytes(name, data):
    out = ['static const unsigned char %s[%d] = {' % (name, len(data))]
    for i in range(0, len(data), 24): out.append(','.join(str(b) for b in data[i:i + 24]) + ',')
    out.append('};')
    return '\n'.join(out)

def main():
    items = []
    for name, (cat, body) in I.items():
        col = COL[cat]
        items.append((name + '@1', raster(svg(body, col, 2.1), 16)))   # 16 px: линии чуть толще, чтобы не размывались
        items.append((name + '@2', raster(svg(body, col, 1.8), 32)))
    for name, (body, col) in GIZMO.items():
        items.append((name + '@1', raster(svg(gizmo(body, col), '#ffffff', 1.9), 64)))
    for s in (1, 2):
        items.append(('Logo@%d' % s, raster(LOGO, 32 * s)))
    items.append(('LogoBig@1', raster(LOGO, 128)))
    atlas, rects = pack(items)
    buf = io.BytesIO(); atlas.save(buf, 'PNG', optimize=True); png = buf.getvalue()
    lines = ['// создано tools/make_icons.py — не править (иконки нарисованы в самом скрипте)',
             c_bytes('kIconAtlasPng', png), 'static const int kIconAtlasW = %d, kIconAtlasH = %d;' % atlas.size,
             'struct IconRect { const char* name; int x, y, w, h; };', 'static const IconRect kIconRects[] = {']
    for n, (x, y, w, h) in sorted(rects.items()): lines.append('  {"%s", %d, %d, %d, %d},' % (n, x, y, w, h))
    lines.append('};')
    open(OUT, 'w').write('\n'.join(lines) + '\n')
    print('атлас', atlas.size, 'png', len(png), 'байт, иконок', len(I), '+ значков', len(GIZMO))
    if os.environ.get('QUANTA_ICON_SHEET'):   # лист для просмотра: QUANTA_ICON_SHEET=sheet.png
        names = list(I.keys()); cols = 12; cell = 72
        sheet = Image.new('RGBA', (cols * cell, ((len(names) + len(GIZMO)) // cols + 1) * cell), (22, 31, 46, 255))
        for i, n in enumerate(names + list(GIZMO.keys())):
            im = dict(items)[n + ('@2' if n in I else '@1')]
            if im.width > 32: im = im.resize((48, 48))
            sheet.alpha_composite(im, ((i % cols) * cell + (cell - im.width) // 2, (i // cols) * cell + (cell - im.height) // 2))
        sheet.save(os.environ['QUANTA_ICON_SHEET'])

main()
# логотип — настоящий, из res/branding/quanta_logo.jpg (заменяет нарисованный Logo в атласе)
import subprocess, sys
subprocess.run([sys.executable, os.path.join(os.path.dirname(os.path.abspath(__file__)), 'embed_logo.py')], check=True)
