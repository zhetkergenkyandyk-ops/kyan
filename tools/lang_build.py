#!/usr/bin/env python3
"""Словари интерфейса: tools/lang/<код>.tsv (русская строка <TAB> перевод) → src/editor/gen_lang.inc.

  python3 tools/lang_extract.py          # собрать ключи из исходников → tools/lang/keys.txt
  python3 tools/lang_build.py            # проверить заглушки и встроить словари в редактор
  python3 tools/lang_build.py --missing en   # какие ключи ещё не переведены на этот язык

Заглушки {0}, {1}… (числа) и «{q}» (имена в кавычках) должны остаться в переводе; порядок {0}, {1} можно менять."""
import os, re, sys, glob

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
LANG = os.path.join(ROOT, 'tools', 'lang')
OUT = os.path.join(ROOT, 'src', 'editor', 'gen_lang.inc')
ORDER = ['en', 'kk', 'uk', 'de', 'es', 'fr', 'pt', 'tr']

def load(code):
    d = {}
    p = os.path.join(LANG, code + '.tsv')
    if not os.path.exists(p): return d
    for n, line in enumerate(open(p, encoding='utf-8'), 1):
        line = line.rstrip('\n')
        if not line or line.startswith('#') or '\t' not in line: continue
        k, v = line.split('\t', 1)
        v = v.replace('\\n', '\n')
        if not v.strip(): continue
        ph = lambda s: (sorted(re.findall(r'\{\d+\}', s)), s.count('«{q}»'))
        if ph(k) != ph(v):
            print('%s.tsv:%d: заглушки не совпадают: %r → %r' % (code, n, k, v)); continue
        d[k] = v
    return d

def cstr(s):
    return '"' + s.replace('\\', '\\\\').replace('"', '\\"').replace('\n', '\\n').replace('\t', '\\t').replace('??', '?\\?') + '"'

def main():
    keys = [k for k in open(os.path.join(LANG, 'keys.txt'), encoding='utf-8').read().split('\n') if k]
    if len(sys.argv) > 2 and sys.argv[1] == '--missing':
        d = load(sys.argv[2])
        for k in keys:
            if k not in d: print(k)
        return
    out = ['// создано tools/lang_build.py из tools/lang/*.tsv — не править', 'static const int kLangKeyCount = %d;' % len(keys)]
    table = []
    for code in ORDER:
        d = load(code)
        known = sum(1 for k in keys if k in d)
        print('%s: %d строк, %d из %d ключей (%.0f%%)' % (code, len(d), known, len(keys), 100.0 * known / max(len(keys), 1)))
        out.append('static const char* const kLang_%s[] = {' % code)
        for k in sorted(d): out.append('  %s, %s,' % (cstr(k), cstr(d[k])))
        out.append('  nullptr};')
        table.append('{"%s", kLang_%s}' % (code, code))
    out.append('static const LangData kLangData[] = {%s};' % ', '.join(table))
    open(OUT, 'w', encoding='utf-8').write('\n'.join(out) + '\n')

main()
