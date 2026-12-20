#!/usr/bin/env python3
"""Собирает сайт в один файл website/index.html: шаблон, переводы,
картинки (data:) и ролики (base64 → blob: в браузере). Запуск: python3 website/src/build.py
(NOZIP=1 — без встроенного архива; сам архив собирает engine/tools/package_win.py)"""
import json, base64, os, re
B=os.path.dirname(os.path.abspath(__file__)) + '/'; W=os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + '/'
o=json.load(open(B+'i18n_base.json')); n=json.load(open(B+'i18n_cinema.json')); fx=json.load(open(B+'i18n_precision.json')); sp=json.load(open(B+'i18n_support.json'))
rt={'en':'Ray tracing','kk':'Сәулелерді трассалау','uk':'Трасування променів','de':'Raytracing','es':'Trazado de rayos','fr':'Lancer de rayons','pt':'Traçado de raios','tr':'Işın izleme'}
T={}
for l in o:
    d=dict(o[l]); d['ftr']=d.pop('f1'); d['f1']=rt[l]; d.update(n[l]); d.update(fx[l]); d.update(sp[l])
    for k in ['g1','g1d','g2','g2d','g3','g3d','g4','g4d','g5','g5d','g_h','g_p','h_meta','h_new','r_c1','r_c2','r_c3','r_h','r_note','r_p','r_t1','r_t2','r_t3']: d.pop(k,None)
    # демо физики убрано — без фразы «потяните мост мышью»
    d['p_p']=d['p_p'].rsplit('. ',1)[0]+'.'
    T[l]=d
t=open(B+'template.html').read()
# русские тексты, которые поменялись
for a,b in [('<small data-i="h_size">22 МБ</small>','<small data-i="h_size">31 МБ</small>'),
            ('И всё это весит 22 мегабайта.','И всё это — архив на 15 мегабайт.'),
            ('<b data-n="22">22</b><span data-i="s5">МБ — весь движок</span>','<b data-n="15">15</b><span data-i="s5">МБ — архив для скачивания</span>'),
            ('Windows x64 · 22 МБ · без установки','Windows x64 · 31 МБ · без установки'),
            ('В архиве: Quanta.exe, исходный код и README.','В архиве: Quanta.exe, движок для Android (экспорт APK), README и лицензии библиотек.'),
            (' Исходный код лежит рядом, в папке source.',''),
            ('Lua 5.4 и девять языков. 22 МБ, без установки.','Lua 5.4 и девять языков. 31 МБ, без установки.')]:
    assert t.count(a)==1,a; t=t.replace(a,b)
t=t.replace('%%T%%',json.dumps(T,ensure_ascii=False,separators=(',',':')))
if True:
    def uri(path, mime):
        return 'data:%s;base64,%s'%(mime, base64.b64encode(open(path,'rb').read()).decode())
    src={}
    cache={}
    def rep(m):
        f=m.group(1); p=src.get(f, W+'img/'+f)
        if f not in cache: cache[f]=uri(p,'image/png' if f.endswith('.png') else 'image/webp')
        return cache[f]
    t=re.sub(r'img/([a-z0-9-]+\.(?:webp|png))',rep,t)
    blobs=''.join('<script type="application/octet-stream" id="b-%s">%s</script>\n'%(v, base64.b64encode(open(W+'video/%s.mp4'%v,'rb').read()).decode()) for v in ['meadow','rocks','showcase','world'])
    # архив движка (только Quanta.exe, README и лицензии) — кнопки «Скачать» отдают его прямо из страницы
    z=W+'downloads/QuantaEngine_win.zip'
    if os.environ.get('NOZIP')!='1' and os.path.exists(z):
        blobs+='<script type="application/octet-stream" id="b-zip">%s</script>\n'%base64.b64encode(open(z,'rb').read()).decode()
    i=t.index('<script>\n{\nconst T'); t=t[:i]+blobs+t[i:]
    out=W+'index.html'
open(out,'w').write(t)
print(out, round(len(t)/1048576,2),'MiB', 'data uris:', len(re.findall('data:image',t)))
