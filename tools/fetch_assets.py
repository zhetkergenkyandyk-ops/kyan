#!/usr/bin/env python3
"""Скачивает исходники ассетов (CC0) с Poly Haven в кэш-папку.

    python3 tools/fetch_assets.py <кэш>
    python3 tools/cook_assets.py  <кэш> ./dmcook ./cook_tree game/assets
"""
import json
import os
import sys
import urllib.request

UA = {"User-Agent": "drift-asset-fetch/1.0"}

# имя в игре -> id на Poly Haven, бюджет треугольников (LOD0), разрезать ли набор на варианты
MODELS = {
    # камни и скалы
    "boulder": ("boulder_01", 9000, False),
    "boulder_dry": ("namaqualand_boulder_02", 9000, False),
    "rocks_moss": ("rock_moss_set_01", 3500, True),
    "moon_rock_a": ("moon_rock_01", 5000, False),
    "moon_rock_b": ("moon_rock_03", 3500, False),
    "rock_face": ("rock_face_01", 9000, False),
    "cliff": ("namaqualand_cliff_01", 14000, False),
    # растения
    "fern": ("fern_02", 1800, True),
    "shrub_a": ("shrub_02", 9000, True),
    "shrub_b": ("shrub_04", 4000, True),
    "weed": ("weed_plant_02", 2500, True),
    "nettle": ("nettle_plant", 3500, True),
    "flower": ("flower_gazania", 3000, True),
    "succulent": ("cheiridopsis_succulent", 6000, True),
    "rooibos": ("wild_rooibos_bush", 9000, True),
    "iceplant": ("crystalline_iceplant", 4000, True),
    "quiver_tree": ("quiver_tree_02", 30000, False),
    "dead_trunk": ("dead_quiver_trunk", 8000, False),
    "log": ("dead_tree_trunk", 7000, False),
    "stump": ("tree_stump_01", 6000, False),
    # камни и ветки из свежего набора
    "boulder_b": ("namaqualand_boulder_03", 7000, False),
    "boulder_c": ("namaqualand_boulder_05", 7000, False),
    "crag": ("coast_rocks_05", 14000, False),
    "stones": ("rock_09", 2000, False),
    "twigs": ("dry_branches_medium_01", 2500, True),
    # корабль
    "instrument": ("vintage_spacecraft_instrument", 9000, False),
    "power_box": ("power_box_01", 9000, False),
    "utility_box": ("utility_box_01", 4000, False),
    "extinguisher": ("korean_fire_extinguisher_01", 6000, False),
    "propane": ("propane_tank", 4000, False),
    "toolbox": ("metal_toolbox", 8000, False),
    "multimeter": ("retro_multimeter", 8000, False),
    "sconce": ("industrial_caged_sconce", 9000, False),
    "pipes": ("modular_industrial_pipes_01", 9000, True),
    "cables": ("modular_electric_cables", 12000, True),
    "generator": ("portable_generator", 14000, False),
    "compressor": ("old_military_compressor", 18000, False),
    "vise": ("bench_vice_01", 3000, False),
    "gas_mask": ("old_gas_mask", 9000, False),
    "jerrycan": ("metal_jerrycan", 6000, False),
    "crate": ("old_military_crate", 8000, False),
    "barrel": ("Barrel_01", 2600, False),
    "lightbulb": ("lightbulb_01", 1500, False),
    "shelves": ("steel_frame_shelves_01", 4300, False),
    "wrench": ("pipe_wrench", 4000, False),
    "radio": ("vintage_radio_transceiver", 16000, False),
    "tool_chest": ("metal_tool_chest", 10000, False),
    "aircon": ("exterior_aircon_unit", 9000, False),
}

# наземные растения (настоящие травинки и лепестки с прозрачностью): имя -> (id, треугольников на куст)
PLANTS = {
    "grass_a": ("grass_medium_01", 1700),
    "grass_b": ("grass_medium_02", 1100),
    "daisy": ("flower_ursinia", 2600),
    "periwinkle": ("periwinkle_plant", 2200),
}

# деревья: имя -> (id, клетка кроны в метрах исходной модели, треугольников ствола)
TREES = {
    "tree_oak": ("island_tree_01", 0.48, 6000),
    "tree_island": ("island_tree_02", 0.42, 5000),
    "tree_small": ("tree_small_02", 0.42, 5000),
    "tree_fir": ("fir_sapling_medium", 0.6, 3500),
    "tree_giant": ("jacaranda_tree", 1.5, 9000),
}

# имя в игре -> (источник, id); лёд и лаву рисует tools/cook_assets.py
TEXTURES = {
    "grass": ("ph", "leafy_grass"),
    "grass_dry": ("ph", "withered_grass"),
    "forest": ("ph", "forest_ground_04"),
    "moss_rock": ("ph", "mossy_rock"),
    "mud": ("ph", "brown_mud_02"),
    "cracked": ("ph", "mud_cracked_dry_03"),
    "red_cracked": ("ph", "cracked_red_ground"),
    "rock": ("ph", "rock_face"),
    "rock_gray": ("ph", "aerial_rocks_02"),
    "rock_dark": ("ph", "dark_rock"),
    "sand": ("ph", "sand_01"),
    "sand_red": ("ph", "red_sand"),
    "sand_wet": ("ph", "damp_sand"),
    "gravel": ("ph", "gravel_ground_01"),
    "snow": ("ph", "snow_02"),
    "regolith": ("ph", "moon_01"),
    "metal_plate": ("ph", "metal_plate"),
    "metal_blue": ("ph", "blue_metal_plate"),
    "metal_rust": ("ph", "rusty_metal_02"),
    "metal_painted": ("ph", "painted_metal_shutter"),
    "metal_grate": ("ph", "metal_grate_rusty"),
    "rubber": ("ph", "rubber_tiles"),
    "leather": ("ph", "brown_leather"),
    "skin": ("ph", "leather_white"),
    "fabric": ("ph", "denim_fabric"),
    "bark": ("ph", "bark_brown_02"),
    # постройки
    "b_wood": ("ph", "rough_wood"),
    "b_deck": ("ph", "wood_floor_deck"),
    "b_block": ("ph", "castle_wall_slates"),
    "b_flag": ("ph", "stone_floor"),
    "b_brick": ("ph", "red_brick_03"),
    "b_concrete": ("ph", "concrete_wall_008"),
    "b_shingle": ("ph", "roof_slates_02"),
    "b_tile": ("ph", "clay_roof_tiles_02"),
    "b_thatch": ("ph", "thatch_roof_angled"),
    "b_sheet": ("ph", "corrugated_iron_02"),
    "b_burlap": ("ph", "hessian_230"),
}


def get(url, path=None):
    if path and os.path.exists(path) and os.path.getsize(path):
        return open(path, "rb").read()
    data = urllib.request.urlopen(urllib.request.Request(url, headers=UA), timeout=120).read()
    if path:
        os.makedirs(os.path.dirname(path), exist_ok=True)
        with open(path, "wb") as f:
            f.write(data)
    return data


def model(cache, name, pid):
    d = os.path.join(cache, "models", name)
    info = json.loads(get("https://api.polyhaven.com/files/" + pid, os.path.join(d, "files.json")))
    g = info["gltf"]
    res = "1k" if "1k" in g else sorted(g)[0]
    g = g[res]["gltf"]
    get(g["url"], os.path.join(d, "model.gltf"))
    for rel, e in g["include"].items():
        p = os.path.normpath(os.path.join(d, rel))
        if not p.startswith(os.path.abspath(d) + os.sep) and not p.startswith(d + os.sep):
            raise ValueError("путь за пределами папки: " + rel)
        get(e["url"], p)
    # альфа листвы лежит отдельной картой
    if "Alpha" in info and res in info["Alpha"]:
        a = info["Alpha"][res]
        a = a.get("png") or a.get("jpg")
        get(a["url"], os.path.join(d, "alpha" + os.path.splitext(a["url"])[1]))


def texture(cache, name, src, tid):
    d = os.path.join(cache, "textures", name)
    info = json.loads(get("https://api.polyhaven.com/files/" + tid, os.path.join(d, "files.json")))
    for key, out in (("Diffuse", "col"), ("nor_gl", "nrm"), ("arm", "orm"), ("Rough", "rough")):
        if key in info:
            get(info[key]["1k"]["jpg"]["url"], os.path.join(d, out + ".jpg"))


def main():
    cache = os.path.abspath(sys.argv[1])
    failed = []
    for name, (pid, _, _) in MODELS.items():
        try:
            model(cache, name, pid)
            print("модель", name)
        except Exception as e:  # noqa: BLE001 — собрать все ошибки разом
            failed.append((name, pid, str(e)))
    for name, spec in list(PLANTS.items()) + list(TREES.items()):
        try:
            model(cache, name, spec[0])
            print("растение", name)
        except Exception as e:  # noqa: BLE001
            failed.append((name, spec[0], str(e)))
    for name, (src, tid) in TEXTURES.items():
        try:
            texture(cache, name, src, tid)
            print("текстура", name)
        except Exception as e:  # noqa: BLE001
            failed.append((name, tid, str(e)))
    for f in failed:
        print("НЕ СКАЧАНО:", *f)
    sys.exit(1 if failed else 0)


if __name__ == "__main__":
    main()
