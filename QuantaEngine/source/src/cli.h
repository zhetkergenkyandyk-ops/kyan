// Quanta: консольные команды (без окна и видеокарты).
//   Quanta --vzm2glb модель.vzm [выход.glb]        .vzm → обычный .glb (картинки в PNG)
//   Quanta --vzm-list модель.vzm                   файлы внутри .vzm
//   Quanta --vzm-extract модель.vzm [папка]        распаковать файлы .vzm
//   Quanta --nsub-build вход.(glb|gltf|vzm) выход.nsub [--base 12000] [--eps 3e-4] [--levels 5] [--threads 0]
//   Quanta --nsub2glb модель.nsub [выход.glb] [--level N]
//   Quanta --nsub-check исходник.glb модель.nsub   точность каждого уровня относительно исходника (расстояния, нормали, узкие треугольники)
#pragma once
namespace cli {
// -1 — это не консольная команда (запускать редактор/игру), иначе код выхода
int run(int argc, char** argv);
}
