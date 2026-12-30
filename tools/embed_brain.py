#!/usr/bin/env python3
"""Веса сети AutoAnim (brain.bin) → src/autoanim/gen_brain.inc: сеть встроена в exe и APK, отдельного файла не нужно.

Запуск: python3 tools/embed_brain.py <путь_к_brain.bin>
Результат уже лежит в репозитории, повторять нужно только после дообучения сети."""
import os, struct, sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
data = open(sys.argv[1], 'rb').read()
assert len(data) % 4 == 0
words = struct.unpack('<%dI' % (len(data) // 4), data)
out = ['// создано tools/embed_brain.py — не править', 'static const uint32_t kBrain[%d] = {' % len(words)]
for i in range(0, len(words), 16):
    out.append(','.join('%du' % w for w in words[i:i + 16]) + ',')
out.append('};')
open(os.path.join(ROOT, 'src', 'autoanim', 'gen_brain.inc'), 'w').write('\n'.join(out) + '\n')
print('веса', len(data), 'байт')
