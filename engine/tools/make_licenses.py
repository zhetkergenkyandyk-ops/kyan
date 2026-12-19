#!/usr/bin/env python3
"""Собирает лицензии сторонних библиотек и шрифтов в THIRD_PARTY_LICENSES.txt для архива с Quanta.exe.
Лицензии MIT, BSD, zlib и SIL OFL требуют прикладывать свой текст и к программе без исходников.
  python3 tools/make_licenses.py <файл-результат>"""
import os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
TP = os.path.join(ROOT, 'thirdparty')

def read(p): return open(os.path.join(TP, p), encoding='utf-8', errors='replace').read()
def block(p, start, end='*/'):
    t = read(p); i = t.rfind(start)
    if i < 0: raise SystemExit('нет лицензии в ' + p)
    j = t.find(end, i); s = t[i:j if j >= 0 else len(t)]
    return '\n'.join(re.sub(r'^\s*\*\s?', '', l) for l in s.split('\n')).strip()
def lines(p, a, b): return '\n'.join(read(p).split('\n')[a - 1:b]).strip()

OFL = """This Font Software is licensed under the SIL Open Font License, Version 1.1.
This license is copied below, and is also available with a FAQ at: https://openfontlicense.org

SIL OPEN FONT LICENSE Version 1.1 - 26 February 2007

PREAMBLE
The goals of the Open Font License (OFL) are to stimulate worldwide development of collaborative font projects, to support the font creation efforts of academic and linguistic communities, and to provide a free and open framework in which fonts may be shared and improved in partnership with others.

The OFL allows the licensed fonts to be used, studied, modified and redistributed freely as long as they are not sold by themselves. The fonts, including any derivative works, can be bundled, embedded, redistributed and/or sold with any software provided that any reserved names are not used by derivative works. The fonts and derivatives, however, cannot be released under any other type of license. The requirement for fonts to remain under this license does not apply to any document created using the fonts or their derivatives.

DEFINITIONS
"Font Software" refers to the set of files released by the Copyright Holder(s) under this license and clearly marked as such. This may include source files, build scripts and documentation.
"Reserved Font Name" refers to any names specified as such after the copyright statement(s).
"Original Version" refers to the collection of Font Software components as distributed by the Copyright Holder(s).
"Modified Version" refers to any derivative made by adding to, deleting, or substituting -- in part or in whole -- any of the components of the Original Version, by changing formats or by porting the Font Software to a new environment.
"Author" refers to any designer, engineer, programmer, technical writer or other person who contributed to the Font Software.

PERMISSION & CONDITIONS
Permission is hereby granted, free of charge, to any person obtaining a copy of the Font Software, to use, study, copy, merge, embed, modify, redistribute, and sell modified and unmodified copies of the Font Software, subject to the following conditions:
1) Neither the Font Software nor any of its individual components, in Original or Modified Versions, may be sold by itself.
2) Original or Modified Versions of the Font Software may be bundled, redistributed and/or sold with any software, provided that each copy contains the above copyright notice and this license. These can be included either as stand-alone text files, human-readable headers or in the appropriate machine-readable metadata fields within text or binary files as long as those fields can be easily viewed by the user.
3) No Modified Version of the Font Software may use the Reserved Font Name(s) unless explicit written permission is granted by the corresponding Copyright Holder. This restriction only applies to the primary font name as presented to the users.
4) The name(s) of the Copyright Holder(s) and the Author(s) of the Font Software shall not be used to promote, endorse or advertise any Modified Version, except to acknowledge the contribution(s) of the Copyright Holder(s) and the Author(s) or with their explicit written permission.
5) The Font Software, modified or unmodified, in part or in whole, must be distributed entirely under this license, and must not be distributed under any other license. The requirement for fonts to remain under this license does not apply to any document created using the Font Software.

TERMINATION
This license becomes null and void if any of the above conditions are not met.

DISCLAIMER
THE FONT SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO ANY WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT OF COPYRIGHT, PATENT, TRADEMARK, OR OTHER RIGHT. IN NO EVENT SHALL THE COPYRIGHT HOLDER BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, INCLUDING ANY GENERAL, SPECIAL, INDIRECT, INCIDENTAL, OR CONSEQUENTIAL DAMAGES, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF THE USE OR INABILITY TO USE THE FONT SOFTWARE OR FROM OTHER DEALINGS IN THE FONT SOFTWARE."""

parts = [
  ('Dear ImGui', read('imgui/LICENSE.txt')),
  ('ImGuizmo', read('imguizmo/LICENSE')),
  ('ImGuiColorTextEdit', read('texteditor/LICENSE')),
  ('GLFW 3.4', read('glfw-3.4.bin.WIN64/LICENSE.md')),
  ('Assimp', read('assimp/LICENSE')),
  ('meshoptimizer', read('meshoptimizer/LICENSE.md')),
  ('LTC (Linearly Transformed Cosines)', read('ltc/LICENSE.txt')),
  ('Lua 5.4', block('lua/lua.h', '* Copyright (C) 1994')),
  ('stb_image', block('stb_image.h', 'This software is available under 2 licenses')),
  ('stb_image_write', block('stb_image_write.h', 'This software is available under 2 licenses')),
  ('stb_truetype', block('stb_truetype.h', 'This software is available under 2 licenses')),
  ('miniaudio', block('miniaudio.h', 'This software is available as a choice of the following licenses')),
  ('cgltf', block('cgltf.h', 'cgltf is distributed under MIT license')),
  ('simplewebp', block('simplewebp.h', 'This software is available under BSD-3-Clause License')),
  ('sdefl', lines('sdefl.h', 74, 110)),
  ('portable-file-dialogs', lines('pfd/portable_file_dialogs.h', 1, 12)),
  ('Noto Sans (шрифт)', 'Copyright 2022 The Noto Project Authors (https://github.com/notofonts/latin-greek-cyrillic)\n\n' + OFL),
  ('JetBrains Mono (шрифт)', 'Copyright 2020 The JetBrains Mono Project Authors (https://github.com/JetBrains/JetBrainsMono)\n\n' + OFL),
]
out = ['Quanta Engine — лицензии сторонних библиотек и шрифтов, встроенных в Quanta.exe',
       'Quanta Engine — third-party licenses for libraries and fonts built into Quanta.exe', '']
for name, text in parts: out += ['=' * 78, name, '=' * 78, text.strip(), '']
open(sys.argv[1], 'w', encoding='utf-8', newline='\r\n').write('\n'.join(out))
print('лицензий:', len(parts))
