#!/usr/bin/env python3
"""Скачивает модели и текстуры природы с Poly Haven (все — CC0).

python3 tools/fetch_assets.py <папка_кэша> [--jobs 8]
Готовые файлы повторно не качаются.
"""
import argparse
import concurrent.futures as cf
import json
import os
import urllib.request

API = "https://api.polyhaven.com/files/"
UA = {"User-Agent": "asset-fetch/1.0"}

MODELS_1K = """
fern_02 fir_sapling pine_sapling_small rock_moss_set_01 rock_moss_set_02 tree_stump_01 tree_stump_02 dead_tree_trunk
dead_tree_trunk_02 grass_medium_01 grass_medium_02 grass_bermuda_01 dandelion_01 rock_face_01 rock_face_02 mountainside
boulder_01 pine_roots moss_01 rock_07 rock_09 stone_01 dry_branches_medium_01 weed_plant_02 nettle_plant periwinkle_plant
pachira_aquatica_01 anthurium_botany_01 calathea_orbifolia_01 island_tree_01 island_tree_02 jacaranda_tree tree_small_02
root_cluster_01 root_cluster_02 shrub_01 shrub_02 shrub_03 shrub_04 shrub_sorrel_01
coast_land_rocks_02 coast_land_rocks_03 coast_land_rocks_04 coast_rocks_01 coast_rocks_02 coast_rocks_03 coast_rocks_05
coastal_cliff_01 coastal_cliff_02 coastal_cliff_04 coast_line_01 crystalline_iceplant
namaqualand_boulder_02 namaqualand_boulder_03 namaqualand_boulder_05 namaqualand_boulder_06 namaqualand_boulders_01
namaqualand_cliff_01 namaqualand_cliff_02 namaqualand_rocks_01 namaqualand_stones_01 quiver_tree_01 quiver_tree_02
dead_quiver_trunk cheiridopsis_succulent flower_gazania flower_ursinia flower_empodium wild_rooibos_bush othonna_cerarioides
searsia_lucida
""".split()

# текстуры земли: цвет, нормали, высота (для смешивания слоёв)
TEXTURES = """
aerial_grass_rock forrest_ground_01 forest_leaves_02 forest_leaves_03 brown_mud_leaves_01 aerial_rocks_02 aerial_rocks_04
rocky_terrain_02 rocky_terrain snow_02 snow_field_aerial coast_sand_01 coast_sand_rocks_02 aerial_beach_01 leafy_grass
sparse_grass rock_face_03 red_sand red_laterite_soil_stones rock_pitted_mossy gravelly_sand mud_forest dirt_aerial_03
bark_brown_02 bark_willow pine_bark mossy_rock aerial_mud_1 cliff_side withered_grass rocky_trail sandy_gravel_02
""".split()


def get(url, path):
    if os.path.exists(path) and os.path.getsize(path) > 0:
        return os.path.getsize(path)
    os.makedirs(os.path.dirname(path), exist_ok=True)
    for attempt in range(4):
        try:
            with urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=120) as r, open(path + ".part", "wb") as f:
                while True:
                    b = r.read(1 << 20)
                    if not b:
                        break
                    f.write(b)
            os.replace(path + ".part", path)
            return os.path.getsize(path)
        except Exception as e:  # noqa: BLE001 — сеть: пробуем ещё раз
            err = e
    raise RuntimeError(f"{url}: {err}")


def info(name, cache):
    p = os.path.join(cache, "api", name + ".json")
    try:
        get(API + name, p)
        return json.load(open(p))
    except Exception:  # noqa: BLE001 — нет такого ассета
        return None


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("cache")
    ap.add_argument("--jobs", type=int, default=8)
    a = ap.parse_args()
    jobs = []
    with cf.ThreadPoolExecutor(a.jobs) as ex:
        for name, d in zip(MODELS_1K, ex.map(lambda n: info(n, a.cache), MODELS_1K)):
            if not d or "gltf" not in d:
                print("нет модели", name)
                continue
            g = d["gltf"].get("1k") or next(iter(d["gltf"].values()))
            g = g["gltf"]
            base = os.path.join(a.cache, "models", name)
            jobs.append((g["url"], os.path.join(base, name + ".gltf")))
            for rel, f in g.get("include", {}).items():
                if ".." in rel.split("/") or rel.startswith("/"):
                    raise SystemExit("подозрительный путь: " + rel)
                jobs.append((f["url"], os.path.join(base, rel)))
            for key in d:                                  # прозрачность листьев лежит отдельной картой
                if key.lower().endswith(("alpha", "opacity")):
                    r = d[key].get("1k") or next(iter(d[key].values()))
                    f = r.get("png") or r.get("jpg")
                    jobs.append((f["url"], os.path.join(base, "alpha", key.lower() + os.path.splitext(f["url"])[1])))
        for name, d in zip(TEXTURES, ex.map(lambda n: info(n, a.cache), TEXTURES)):
            if not d:
                print("нет текстуры", name)
                continue
            for key in ("Diffuse", "nor_gl", "Displacement", "Rough"):
                m = d.get(key)
                if not m:
                    print("нет карты", key, name)
                    continue
                r = m.get("2k") or m.get("1k")
                f = r.get("jpg") or r.get("png")
                jobs.append((f["url"], os.path.join(a.cache, "textures", name, key + os.path.splitext(f["url"])[1])))
        total = sum(ex.map(lambda j: get(*j), jobs))
    print(f"готово: файлов {len(jobs)}, {total / 1e6:.0f} МБ")


if __name__ == "__main__":
    main()
