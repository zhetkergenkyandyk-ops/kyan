#!/usr/bin/env python3
"""Архив для игроков: только сам движок, без исходников.
  python3 tools/package_win.py <путь к Quanta.exe> <архив.zip> [libquanta.so для Android] [libvulkan_lvp.so]
Внутри: QuantaEngine/Quanta.exe, README.txt (без раздела о сборке), THIRD_PARTY_LICENSES.txt
и android/arm64-v8a/libquanta.so — движок для экспорта игр в APK (+ libvulkan_lvp.so — встроенный Vulkan 1.3)."""
import os, re, sys, zipfile, subprocess, tempfile
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))

def player_readme():
    t = open(os.path.join(ROOT, 'README.txt'), encoding='utf-8').read()
    t = t.replace('Она НЕ зашифрована и не упакована: весь исходный код лежит рядом в папке source\\.',
                  'Это готовая сборка для игроков и авторов игр: исходный код в архив не входит.')
    t = re.sub(r' Словари: source/tools/lang/<код>\.tsv \(строка «русский текст<TAB>перевод»\),\n\s*сборка — python3 tools/lang_build\.py\.', '', t)
    t = re.sub(r'\nСайт движка: папка website/.*?\n(?:  .*\n)*', '\n', t)
    t = t.replace('исходники и лицензия: source\\thirdparty\\assimp.', 'лицензия — в THIRD_PARTY_LICENSES.txt.')
    t = re.sub(r'\nСборка из исходников \(source\\\)\n-+\n(?:.*\n?)*$', '\n', t)
    t = t.rstrip() + '\n\nЛицензии встроенных библиотек и шрифтов — в файле THIRD_PARTY_LICENSES.txt.\n'
    if 'source\\' in t or 'source/' in t: raise SystemExit('в README для игроков осталось упоминание source')
    return t.replace('\n', '\r\n')

def main():
    exe, out = sys.argv[1], sys.argv[2]
    lic = os.path.join(tempfile.mkdtemp(), 'lic.txt')
    subprocess.check_call([sys.executable, os.path.join(ROOT, 'tools', 'make_licenses.py'), lic])
    if os.path.exists(out): os.remove(out)
    with zipfile.ZipFile(out, 'w', zipfile.ZIP_DEFLATED, compresslevel=9) as z:
        z.write(exe, 'QuantaEngine/Quanta.exe')
        z.writestr('QuantaEngine/README.txt', player_readme().encode('utf-8'))
        z.write(lic, 'QuantaEngine/THIRD_PARTY_LICENSES.txt')
        if len(sys.argv) > 3: z.write(sys.argv[3], 'QuantaEngine/android/arm64-v8a/libquanta.so')
        if len(sys.argv) > 4: z.write(sys.argv[4], 'QuantaEngine/android/arm64-v8a/libvulkan_lvp.so')
        demo = os.path.join(ROOT, 'examples', 'auto_character')   # демо «Авто-персонаж»: запуск одним щелчком
        for dp, _, fns in os.walk(demo):
            for fn in sorted(fns):
                p = os.path.join(dp, fn); z.write(p, 'QuantaEngine/demo_auto_character/' + os.path.relpath(p, demo).replace(os.sep, '/'))
        z.writestr('QuantaEngine/DEMO_auto_character.bat', '@echo off\r\nstart "" "%~dp0Quanta.exe" --run "%~dp0demo_auto_character"\r\n')
    print(out, os.path.getsize(out) // 1024, 'КБ')
main()
