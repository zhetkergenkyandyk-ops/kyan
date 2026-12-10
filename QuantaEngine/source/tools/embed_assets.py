#!/usr/bin/env python3
"""Встраиваемые данные редактора Quanta: шрифты (Noto Sans, JetBrains Mono — подмножество латиница+кириллица)
и атлас иконок (SVG-иконки редактора Godot, MIT) → src/editor/gen_*.inc.

Запуск: python3 tools/embed_assets.py <папка_иконок_godot> <папка_шрифтов_fontsource>
Результат уже лежит в репозитории, повторять нужно только при смене набора иконок/шрифтов."""
import io, os, sys, re
from PIL import Image
import cairosvg
from fontTools.ttLib import TTFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'src', 'editor')

# имя в движке → файл Godot (без icon_ и .svg)
ICONS = {
    # узлы
    'Node': 'node', 'Node3D': 'spatial', 'MeshInstance3D': 'mesh_instance', 'Camera3D': 'camera',
    'DirectionalLight3D': 'directional_light', 'OmniLight3D': 'omni_light', 'SpotLight3D': 'spot_light',
    'WorldEnvironment': 'world_environment', 'StaticBody3D': 'static_body', 'RigidBody3D': 'rigid_body',
    'CharacterBody3D': 'kinematic_body', 'CollisionShape3D': 'collision_shape', 'Area3D': 'area',
    'Label3D': 'label_3d', 'Marker3D': 'position_3d', 'Timer': 'timer', 'AnimationPlayer': 'animation_player',
    'AudioStreamPlayer3D': 'audio_stream_player_3_d', 'CPUParticles3D': 'c_p_u_particles', 'Object': 'object',
    # ресурсы
    'BoxMesh': 'cube_mesh', 'SphereMesh': 'sphere_mesh', 'CapsuleMesh': 'capsule_mesh', 'CylinderMesh': 'cylinder_mesh',
    'PlaneMesh': 'plane_mesh', 'PrismMesh': 'prism_mesh', 'QuadMesh': 'quad_mesh', 'Mesh': 'mesh', 'ArrayMesh': 'array_mesh',
    'StandardMaterial3D': 'spatial_material', 'Environment': 'environment', 'ImageTexture': 'image_texture',
    'PackedScene': 'packed_scene', 'Script': 'script', 'TextFile': 'text_file', 'ProceduralSky': 'procedural_sky',
    'BoxShape3D': 'box_shape', 'SphereShape3D': 'sphere_shape', 'CapsuleShape3D': 'capsule_shape',
    # интерфейс
    'Add': 'add', 'Play': 'main_play', 'PlayScene': 'play_scene', 'PlayCustom': 'play_custom', 'Pause': 'pause', 'Stop': 'stop',
    'ToolSelect': 'tool_select', 'ToolMove': 'tool_move', 'ToolRotate': 'tool_rotate', 'ToolScale': 'tool_scale',
    'Reload': 'reload', 'Search': 'search', 'Instance': 'instance', 'Load': 'load', 'Save': 'save', 'Remove': 'remove',
    'Visible': 'GUI_visibility_visible', 'Hidden': 'GUI_visibility_hidden', 'ArrowDown': 'GUI_tree_arrow_down',
    'ArrowRight': 'GUI_tree_arrow_right', 'ScriptCreate': 'script_create', 'ScriptRemove': 'script_remove',
    'Folder': 'folder', 'File': 'file', 'Filesystem': 'filesystem', 'Edit': 'edit', 'Close': 'close',
    'StatusError': 'status_error', 'StatusWarning': 'status_warning', 'StatusSuccess': 'status_success',
    'Favorites': 'favorites', 'Back': 'back', 'Forward': 'forward', 'Lock': 'lock', 'Unlock': 'unlock',
    'Groups': 'groups', 'Signals': 'signals', 'Signal': 'signal', 'Snap': 'snap', 'SnapGrid': 'snap_grid',
    'Transform': 'transform', 'Help': 'help', 'History': 'history', 'Debug': 'debug', 'Info': 'information_sign',
    'ErrorSign': 'error_sign', 'CopyNodePath': 'copy_node_path', 'Duplicate': 'duplicate', 'Rename': 'rename',
    'MoveUp': 'move_up', 'MoveDown': 'move_down', 'Collapse': 'collapse', 'Expand': 'expand_tree', 'New': 'new',
    'Open': 'open', 'Tools': 'tools', 'View3D': '3_d', 'View2D': '2_d', 'AssetLib': 'asset_lib', 'Sort': 'sort',
    'FileList': 'file_list', 'FileThumbnail': 'file_thumbnail', 'Grid': 'grid', 'TripleBar': 'triple_bar',
    'Checked': 'GUI_checked', 'Unchecked': 'GUI_unchecked', 'Dropdown': 'GUI_dropdown', 'Keyboard': 'keyboard',
    'Mouse': 'mouse', 'Joypad': 'joypad', 'Color': 'color', 'Bool': 'bool', 'Int': 'int', 'Float': 'float',
    'Vector3': 'vector3', 'String': 'string', 'Enum': 'enum', 'ZoomLess': 'zoom_less', 'ZoomMore': 'zoom_more',
    'ZoomReset': 'zoom_reset', 'Ruler': 'ruler', 'GuiClose': 'gui_close', 'GuiTabMenu': 'GUI_tab_menu',
    'Clear': 'clear', 'ActionCopy': 'action_copy', 'Pin': 'pin', 'ExternalLink': 'external_link', 'Heart': 'heart',
    'MaterialPreviewSphere': 'material_preview_sphere', 'MaterialPreviewCube': 'material_preview_cube',
    'Environment3D': 'environment', 'Tree': 'tree', 'ImportCheck': 'import_check', 'ImportFail': 'import_fail',
    # интерфейс игры и прочее
    'Control': 'control', 'Label': 'label', 'Button': 'button', 'ColorRect': 'color_rect', 'ProgressBar': 'progress_bar',
    'CylinderShape3D': 'cylinder_shape', 'ConcavePolygonShape3D': 'concave_polygon_shape', 'ActionCut': 'action_cut', 'ActionPaste': 'action_paste',
    'Key': 'key', 'MemberMethod': 'member_method', 'MemberProperty': 'member_property', 'MemberSignal': 'member_signal', 'Reparent': 'reparent',
    'NewRoot': 'new_root', 'Panel': 'panel', 'TextureRect': 'texture_rect', 'EditorPivot': 'editor_pivot', 'ControlAnchor': 'editor_control_anchor',
    'InstanceOptions': 'instance_options', 'NodeWarning': 'node_warning', 'Slot': 'slot', 'ScriptExtend': 'script_extend', 'Sprite3D': 'sprite_3d',
    'RayCast3D': 'ray_cast', 'Vector2': 'vector2', 'RotateLeft': 'rotate_left', 'RotateRight': 'rotate_right', 'Node2D': 'node_2d',
    'CanvasLayer': 'canvas_layer', 'World': 'world', 'PlayStart': 'play_start', 'LockViewport': 'lock_viewport', 'Xray': 'GUI_visibility_xray',
    'MiniObject': 'mini_object', 'AudioStreamPlayer': 'audio_stream_player', 'ListSelect': 'list_select', 'Panels2': 'panels_2',
}
# крупные значки во вьюпорте (рисуются в мире)
GIZMO = {'GizmoLight': 'gizmo_light', 'GizmoDirLight': 'gizmo_directional_light', 'GizmoSpotLight': 'gizmo_spot_light',
         'GizmoCamera': 'gizmo_camera', 'GizmoListener': 'gizmo_listener', 'GizmoParticles': 'gizmo_c_p_u_particles'}

def raster(path, size):
    png = cairosvg.svg2png(url=path, output_width=size, output_height=size)
    return Image.open(io.BytesIO(png)).convert('RGBA')

def pack(items):
    """простая упаковка по полкам: items = [(name, Image)] → атлас, {name: (x, y, w, h)}"""
    W = 512; x = y = rowh = 0; rects = {}
    for name, im in sorted(items, key=lambda t: -t[1].height):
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
    icons_dir, fonts_dir = sys.argv[1], sys.argv[2]
    items = []
    for name, f in ICONS.items():
        for scale in (1, 2):
            p = os.path.join(icons_dir, 'icon_%s.svg' % f)
            if not os.path.exists(p): print('нет иконки', f); break
            items.append(('%s@%d' % (name, scale), raster(p, 16 * scale)))
    for name, f in GIZMO.items():
        items.append((name + '@1', raster(os.path.join(icons_dir, 'icon_%s.svg' % f), 64)))
    # логотип Quanta: свой (орбиты вокруг ядра), не логотип Godot
    logo = '''<svg xmlns="http://www.w3.org/2000/svg" viewBox="0 0 64 64"><g fill="none" stroke-width="3.2">
    <ellipse cx="32" cy="32" rx="27" ry="10" stroke="#5fb2ff" transform="rotate(30 32 32)"/>
    <ellipse cx="32" cy="32" rx="27" ry="10" stroke="#8fd4ff" transform="rotate(-30 32 32)"/>
    <ellipse cx="32" cy="32" rx="27" ry="10" stroke="#3f86ff" transform="rotate(90 32 32)"/></g>
    <circle cx="32" cy="32" r="7.5" fill="#e8f4ff"/><circle cx="32" cy="32" r="4" fill="#5fb2ff"/></svg>'''
    for s in (1, 2):
        items.append(('Logo@%d' % s, Image.open(io.BytesIO(cairosvg.svg2png(bytestring=logo.encode(), output_width=32 * s, output_height=32 * s))).convert('RGBA')))
    items.append(('LogoBig@1', Image.open(io.BytesIO(cairosvg.svg2png(bytestring=logo.encode(), output_width=128, output_height=128))).convert('RGBA')))
    atlas, rects = pack(items)
    buf = io.BytesIO(); atlas.save(buf, 'PNG', optimize=True); png = buf.getvalue()
    lines = ['// создано tools/embed_assets.py — не править', '// иконки: редактор Godot Engine (MIT, (c) Juan Linietsky, Ariel Manzur и участники Godot)',
             c_bytes('kIconAtlasPng', png), 'static const int kIconAtlasW = %d, kIconAtlasH = %d;' % atlas.size,
             'struct IconRect { const char* name; int x, y, w, h; };', 'static const IconRect kIconRects[] = {']
    for n, (x, y, w, h) in sorted(rects.items()): lines.append('  {"%s", %d, %d, %d, %d},' % (n, x, y, w, h))
    lines.append('};')
    open(os.path.join(OUT, 'gen_icons.inc'), 'w').write('\n'.join(lines) + '\n')
    print('атлас', atlas.size, 'png', len(png), 'байт, иконок', len(rects))
    # шрифты: woff2 → ttf, без лишних таблиц
    fl = ['// создано tools/embed_assets.py — не править', '// Noto Sans (SIL OFL 1.1), JetBrains Mono (SIL OFL 1.1)']
    total = 0
    for var, fam, sub, w in [('kFontSansLat', 'noto-sans', 'latin', 400), ('kFontSansCyr', 'noto-sans', 'cyrillic', 400),
                             ('kFontBoldLat', 'noto-sans', 'latin', 600), ('kFontBoldCyr', 'noto-sans', 'cyrillic', 600),
                             ('kFontMonoLat', 'jetbrains-mono', 'latin', 400), ('kFontMonoCyr', 'jetbrains-mono', 'cyrillic', 400)]:
        p = os.path.join(fonts_dir, fam, 'package', 'files', '%s-%s-%d-normal.woff2' % (fam, sub, w))
        f = TTFont(p); f.flavor = None
        for t in ('GSUB', 'GPOS', 'GDEF', 'DSIG'):   # ImGui не использует OpenType-лигатуры
            if t in f: del f[t]
        b = io.BytesIO(); f.save(b); data = b.getvalue(); total += len(data)
        fl.append(c_bytes(var, data))
    open(os.path.join(OUT, 'gen_fonts.inc'), 'w').write('\n'.join(fl) + '\n')
    print('шрифты', total, 'байт')

main()
