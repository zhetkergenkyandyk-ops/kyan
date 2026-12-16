# Репак «Ловкость рук» (Windows x64)

Три части 7-Zip-архива: `LovkostRuk.7z.001`, `.002`, `.003` (≈27 МБ, внутри 49 МБ).

1. Скачайте все части в одну папку.
2. Откройте `LovkostRuk.7z.001` в 7-Zip (или WinRAR) и распакуйте — остальные части подхватятся сами.
3. Запустите `LovkostRuk\LovkostRuk.exe`.

Нужна видеокарта с Vulkan 1.3 (NVIDIA GTX 900+, AMD RX 400+, Intel UHD 6xx+) и свежий драйвер.
Контрольные суммы — в `SHA256SUMS.txt`. Пересобрать репак: `python3 tools/build_repack.py --engine Quanta.exe`.
