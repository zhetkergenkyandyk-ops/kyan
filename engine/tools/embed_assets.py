#!/usr/bin/env python3
"""Встраиваемые шрифты редактора Quanta (Noto Sans, JetBrains Mono — подмножества латиница, кириллица и их расширения: казахский, украинский, турецкий, польский…) → src/editor/gen_fonts.inc.
Иконки рисует отдельный скрипт tools/make_icons.py.

Запуск: python3 tools/embed_assets.py <папка_шрифтов_fontsource>
Результат уже лежит в репозитории, повторять нужно только при смене шрифтов."""
import io, os, sys, re
from fontTools.ttLib import TTFont

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
OUT = os.path.join(ROOT, 'src', 'editor')

def c_bytes(name, data):
    out = ['static const unsigned char %s[%d] = {' % (name, len(data))]
    for i in range(0, len(data), 24): out.append(','.join(str(b) for b in data[i:i + 24]) + ',')
    out.append('};')
    return '\n'.join(out)

def main():
    fonts_dir = sys.argv[1]
    # шрифты: woff2 → ttf, без лишних таблиц
    fl = ['// создано tools/embed_assets.py — не править', '// Noto Sans (SIL OFL 1.1), JetBrains Mono (SIL OFL 1.1)']
    total = 0
    for var, fam, sub, w in [('kFontSansLat', 'noto-sans', 'latin', 400), ('kFontSansCyr', 'noto-sans', 'cyrillic', 400),
                             ('kFontBoldLat', 'noto-sans', 'latin', 600), ('kFontBoldCyr', 'noto-sans', 'cyrillic', 600),
                             ('kFontMonoLat', 'jetbrains-mono', 'latin', 400), ('kFontMonoCyr', 'jetbrains-mono', 'cyrillic', 400),
                             ('kFontSansLatX', 'noto-sans', 'latin-ext', 400), ('kFontSansCyrX', 'noto-sans', 'cyrillic-ext', 400),
                             ('kFontBoldLatX', 'noto-sans', 'latin-ext', 600), ('kFontBoldCyrX', 'noto-sans', 'cyrillic-ext', 600),
                             ('kFontMonoLatX', 'jetbrains-mono', 'latin-ext', 400), ('kFontMonoCyrX', 'jetbrains-mono', 'cyrillic-ext', 400)]:
        p = os.path.join(fonts_dir, fam, 'package', 'files', '%s-%s-%d-normal.woff2' % (fam, sub, w))
        f = TTFont(p); f.flavor = None
        for t in ('GSUB', 'GPOS', 'GDEF', 'DSIG'):   # ImGui не использует OpenType-лигатуры
            if t in f: del f[t]
        b = io.BytesIO(); f.save(b); data = b.getvalue(); total += len(data)
        fl.append(c_bytes(var, data))
    open(os.path.join(OUT, 'gen_fonts.inc'), 'w').write('\n'.join(fl) + '\n')
    print('шрифты', total, 'байт')

main()
