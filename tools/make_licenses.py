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

APACHE = '''Licensed under the Apache License, Version 2.0 (the "License"); you may not use this file except in compliance with the License.
You may obtain a copy of the License at http://www.apache.org/licenses/LICENSE-2.0

Unless required by applicable law or agreed to in writing, software distributed under the License is distributed on an "AS IS" BASIS,
WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied. See the License for the specific language governing permissions and
limitations under the License.'''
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
  ('Android NDK: native_app_glue (движок для Android, android/arm64-v8a/libquanta.so)', 'Copyright (C) 2010 The Android Open Source Project\n\n' + APACHE),
  ('Mesa 3D: lavapipe — встроенный программный Vulkan 1.3 (android/arm64-v8a/libvulkan_lvp.so)', '''Copyright © 2019 Red Hat. Copyright The Mesa 3D Graphics Library authors (https://mesa3d.org)

Permission is hereby granted, free of charge, to any person obtaining a copy of this software and associated documentation files (the "Software"), to deal in the Software without restriction, including without limitation the rights to use, copy, modify, merge, publish, distribute, sublicense, and/or sell copies of the Software, and to permit persons to whom the Software is furnished to do so, subject to the following conditions:

The above copyright notice and this permission notice (including the next paragraph) shall be included in all copies or substantial portions of the Software.

THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY, FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT.  IN NO EVENT SHALL THE AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM, OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN THE SOFTWARE.

Mesa 25.2.8 (lavapipe, llvmpipe, NIR, util). Some files of Mesa carry other permissive licenses (BSD, zlib-style, public domain); the full list is in docs/license.rst of the Mesa source: https://archive.mesa3d.org/mesa-25.2.8.tar.xz'''),
  ('LLVM 18.1.8 и libc++ (движок для Android libquanta.so; компилятор шейдеров в libvulkan_lvp.so)', 'Copyright (c) 2009-2019 by the contributors listed in CREDITS.TXT (https://github.com/llvm/llvm-project)\n\n' + APACHE + '\n\n--- LLVM Exceptions to the Apache 2.0 License ---\nAs an exception, if, as a result of your compiling your source code, portions of this Software are embedded into an Object form of such source code, you may redistribute such embedded portions in such Object form without complying with the conditions of Sections 4(a), 4(b) and 4(d) of the License.\n\nIn addition, if you combine or link compiled forms of this Software with software that is licensed under the GPLv2 ("Combined Software") and if a court of competent jurisdiction determines that the patent provision (Section 3), the indemnity provision (Section 9) or other Section of the License conflicts with the conditions of the GPLv2, you may retroactively and prospectively choose to deem waived or otherwise exclude such Section(s) of the License, but only in their entirety and only with respect to the Combined Software.'),
  ('Noto Sans (шрифт)', 'Copyright 2022 The Noto Project Authors (https://github.com/notofonts/latin-greek-cyrillic)\n\n' + OFL),
  ('JetBrains Mono (шрифт)', 'Copyright 2020 The JetBrains Mono Project Authors (https://github.com/JetBrains/JetBrainsMono)\n\n' + OFL),
]
out = ['Quanta Engine — лицензии сторонних библиотек и шрифтов, встроенных в Quanta.exe',
       'Quanta Engine — third-party licenses for libraries and fonts built into Quanta.exe', '']
for name, text in parts: out += ['=' * 78, name, '=' * 78, text.strip(), '']
open(sys.argv[1], 'w', encoding='utf-8', newline='\r\n').write('\n'.join(out))
print('лицензий:', len(parts))
