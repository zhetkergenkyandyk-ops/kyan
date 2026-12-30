"""Собирает русские строки интерфейса из исходников → tools/lang/keys.txt (ключ на строку).
Ключ нормализован так же, как в редакторе во время работы (src/editor/i18n.cpp):
числа и спецификаторы printf заменяются на {0}, {1}…, «имена в кавычках» — на «{q}», строки режутся по \\n."""
import os, re, sys
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SRC = os.path.join(ROOT, 'src')
lit = re.compile(r'(?<![A-Za-z0-9_])(?:u8)?"((?:[^"\\\n]|\\.)*)"')
cyr = re.compile('[\u0400-\u04FF]')
def unescape(s):
    out = []; i = 0
    while i < len(s):
        c = s[i]
        if c == '\\' and i + 1 < len(s):
            n = s[i + 1]; i += 2
            out.append({'n': '\n', 't': '\t', '"': '"', '\\': '\\', "'": "'", '0': ''}.get(n, n)); continue
        out.append(c); i += 1
    return ''.join(out)
num = re.compile(r'%[-+ #0]*\d*(?:\.\d+)?[hlL]*[diufFeEgGsxXcp]|[-+]?\d+(?:[.,]\d+)*')
quoted = re.compile(r'«[^»]*»')
def norm(s):
    s = quoted.sub('«{q}»', s)
    k = [0]
    def rep(m):
        r = '{%d}' % k[0]; k[0] += 1; return r
    return num.sub(rep, s)
def keys_of(text):
    for line in text.split('\n'):
        line = line.strip()
        if not line or not cyr.search(line): continue
        if '##' in line: line = line.split('##')[0].strip()
        if line and cyr.search(line): yield norm(line)
def main():
    seen = {}
    for dp, _, fns in os.walk(SRC):
        for fn in fns:
            if not fn.endswith(('.cpp', '.h', '.inc')) or fn.startswith('gen_') or fn.startswith('i18n') or fn in ('commands.cpp', 'poses.cpp'): continue   # словарь команд — не интерфейс
            src = open(os.path.join(dp, fn), encoding='utf-8', errors='replace').read()
            src = re.sub(r'//[^\n]*', lambda m: '' if '"' not in m.group(0) else m.group(0), src)
            for m in lit.finditer(src):
                s = unescape(m.group(1))
                if not cyr.search(s): continue
                # списки «A,B,C» (перечисления свойств) и «Подпись=Класс»
                parts = [s]
                if ',' in s and '\n' not in s and ' ' not in s.replace(', ', ',').split(',')[0][:0]:
                    if re.fullmatch(r'[^,]+(,[^,]+)+', s) and len(s) < 300 and s.count(',') >= 1 and not re.search(r'[.!?:;]\s', s):
                        parts += [p.split('=')[0] for p in s.split(',')]
                for p in parts:
                    for k in keys_of(p): seen.setdefault(k, fn)
    out = os.path.join(ROOT, 'tools', 'lang', 'keys.txt')
    ks = sorted(seen)
    open(out, 'w', encoding='utf-8').write('\n'.join(k.replace('\t', ' ') for k in ks) + '\n')
    print(len(ks), 'ключей,', sum(len(k) for k in ks), 'символов')
main()
