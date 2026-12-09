#!/usr/bin/env python3
"""Озвучка «Иллюзии тени» нейроголосами Microsoft (edge-tts).

Собирает все реплики из Lua-скриптов игры, определяет голос говорящего (как это делает
scripts/core/voice.lua во время игры) и синтезирует mp3 в game/assets/voice/<fnv1a>.mp3.

    python3 tools/voice_gen.py game [--dry] [--jobs 4]
"""
import asyncio, json, os, re, subprocess, sys

ROOT = sys.argv[1] if len(sys.argv) > 1 and not sys.argv[1].startswith("-") else "game"
DRY = "--dry" in sys.argv
JOBS = int(sys.argv[sys.argv.index("--jobs") + 1]) if "--jobs" in sys.argv else 4
OUT = os.path.join(ROOT, "assets", "voice")

# --- голоса: читаем таблицу прямо из voice.lua, чтобы не было расхождений
VLUA = open(os.path.join(ROOT, "scripts/core/voice.lua"), encoding="utf-8").read()
VOICES = {k: (a, b, c) for k, a, b, c in re.findall(r'(\w+)\s*=\s*\{\s*"([^"]+)",\s*"([^"]+)",\s*"([^"]+)"\s*\}', VLUA)}
MALE = re.search(r'V\.MALE\s*=\s*\{([^}]*)\}', VLUA).group(1)
MALE = re.findall(r'"(\w+)"', MALE)
FEMALE = re.findall(r'"(\w+)"', re.search(r'V\.FEMALE\s*=\s*\{([^}]*)\}', VLUA).group(1))
CHAR = dict(re.findall(r'(\w+)\s*=\s*"(\w+)"', re.search(r'V\.CHAR\s*=\s*\{([^}]*)\}', VLUA).group(1)))
NAME = dict(re.findall(r'\["([^"]+)"\]\s*=\s*"(\w+)"', re.search(r'V\.NAME\s*=\s*\{(.*?)\}\n', VLUA, re.S).group(1)))
FEMALE_CHARS = {"countess", "nurse", "handler", "waiter_f"}
GENERIC = MALE + FEMALE


def fnv(s: str) -> str:
    h = 2166136261
    for b in s.encode("utf-8"):
        h ^= b
        h = (h * 16777619) & 0xFFFFFFFF
    return "%08x" % h


def is_female(char):
    return char in FEMALE_CHARS or re.search(r"_f\d", char or "") is not None


def code_for(id_, char):
    if char in CHAR:
        return CHAR[char]
    pool = FEMALE if is_female(char) else MALE
    return pool[int(fnv(id_ or char or "x")[:6], 16) % len(pool) + 0]


def unlua(s):
    return s.replace('\\n', '\n').replace('\\"', '"').replace("\\\\", "\\")


LSTR = r'"((?:[^"\\\n]|\\.)*)"'
lines = {}  # (code, text) -> источник


def add(code, text, src):
    text = unlua(text)
    if not text.strip() or code not in VOICES:
        return
    lines.setdefault((code, text), src)


# --- сюжет: брифинги/финалы читаем самим Lua (там длинные строки [[...]])
story = subprocess.run(["lua5.4", "-e", f"""
local S = dofile("{ROOT}/scripts/story.lua")
local function esc(s) return (s:gsub('\\\\', '\\\\\\\\'):gsub('"', '\\\\"'):gsub('\\n', '\\\\n')) end
local out = {{}}
for _, m in ipairs(S.missions) do
  out[#out+1] = '["vera","' .. esc(m.briefing) .. '"]'
  if m.outro then out[#out+1] = '["vera","' .. esc(m.outro) .. '"]' end
end
out[#out+1] = '["valet","' .. esc(S.ending) .. '"]'
print("[" .. table.concat(out, ",") .. "]")
"""], capture_output=True, text=True, check=True).stdout
for code, text in json.loads(story):
    lines.setdefault((code, text), "story")

# --- скрипты
for dp, _, fs in os.walk(os.path.join(ROOT, "scripts")):
    for f in fs:
        if not f.endswith(".lua") or f == "story.lua":
            continue
        path = os.path.join(dp, f)
        src = open(path, encoding="utf-8").read()
        # переменные-НПС уровня: X = npc { id = "...", ... char = "..." }
        vars_ = {}
        for m in re.finditer(r'(\w+)\s*=\s*npc\s*\{\s*id\s*=\s*"(\w+)"[^\n]*?char\s*=\s*"(\w+)"', src):
            vars_[m.group(1)] = code_for(m.group(2), m.group(3))
        # UI.say("Кто", "текст")
        for m in re.finditer(r'UI\.say\(\s*' + LSTR + r'\s*,\s*' + LSTR, src):
            who = unlua(m.group(1))
            if who in NAME:
                add(NAME[who], m.group(2), path)
        # X:say("текст")
        for m in re.finditer(r'(\w+):say\(\s*' + LSTR, src):
            v = m.group(1)
            codes = [vars_[v]] if v in vars_ else (GENERIC + ["baron", "countess"])
            for c in codes:
                add(c, m.group(2), path)
        # U.choice({ ... }) в репликах НПС
        if f == "npc.lua":
            for m in re.finditer(r'U\.choice\(\{(.*?)\}\)', src, re.S):
                for t in re.findall(LSTR, m.group(1)):
                    for c in GENERIC + ["baron", "countess"]:
                        add(c, t, path)
        # диалоги { 1, "текст" } / { 2, "текст" }
        for m in re.finditer(r'\{\s*([12]|\d+)\s*,\s*' + LSTR + r'\s*\}', src):
            for c in GENERIC + ["baron", "countess"]:
                add(c, m.group(2), path)

print(f"реплик: {len(lines)}  (уникальных текстов: {len({t for _, t in lines})})", flush=True)
os.makedirs(OUT, exist_ok=True)
with open(os.path.join(OUT, "manifest.tsv"), "w", encoding="utf-8") as mf:
    for (code, text), src in sorted(lines.items()):
        mf.write(f"{fnv(code + '|' + text)}\t{code}\t{os.path.relpath(src, ROOT) if src != 'story' else 'story'}\t{text[:80].replace(chr(10), ' ')}\n")
if DRY:
    sys.exit(0)

import edge_tts  # noqa: E402

PROXY = os.environ.get("HTTPS_PROXY") or os.environ.get("https_proxy")
sem = asyncio.Semaphore(JOBS)
done = fail = 0


async def synth(code, text):
    global done, fail
    path = os.path.join(OUT, fnv(code + "|" + text) + ".mp3")
    if os.path.exists(path) and os.path.getsize(path) > 0:
        done += 1
        return
    voice, pitch, rate = VOICES[code]
    # для чтения вслух убираем служебные метки «ИМЯ:» в начале брифинга
    say = re.sub(r"^[А-ЯЁ ,«»]+:\s*", "", text) if len(text) > 300 else text
    async with sem:
        for attempt in range(7):
            v = voice
            if attempt >= 4 and voice == "ru-RU-DmitryNeural":
                v = "en-US-AndrewMultilingualNeural"  # Дмитрий иногда недоступен
            try:
                c = edge_tts.Communicate(say, v, pitch=pitch, rate=rate, proxy=PROXY)
                await c.save(path + ".part")
                if os.path.getsize(path + ".part") > 0:
                    os.replace(path + ".part", path)
                    done += 1
                    if done % 25 == 0:
                        print(f"  готово {done}/{len(lines)}", flush=True)
                    return
            except Exception as e:  # noqa: BLE001
                err = str(e)[:90]
            await asyncio.sleep(1.5 * (attempt + 1))
        fail += 1
        print(f"  НЕ УДАЛОСЬ [{code}] {text[:50]!r}: {err}", flush=True)


async def main():
    await asyncio.gather(*(synth(c, t) for (c, t) in lines))

asyncio.run(main())
print(f"итого: {done} файлов, ошибок {fail}")
