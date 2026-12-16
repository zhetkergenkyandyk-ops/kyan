// Точные числа: формулы и единицы в полях ввода, запись чисел без потери точности, разбор векторов и цветов из текста.
// Без зависимостей от остального движка (проверяется отдельно: quanta --precision-test).
#pragma once
#include <string>
#include <vector>

namespace numtext {
struct Ctx {
  double cur = 0;          // текущее значение поля: «x» в формуле и основа для «+=», «-=», «*=», «/=»
  bool angleDeg = false;   // поле показывает градусы: «1 rad» → 57,29…; иначе «90°» и «90 deg» переводятся в радианы
};
// Формула в поле ввода. Понимает:
//   числа с точкой или запятой (0,5), 1e-3; + − * / ^ и скобки; знаки × ÷ · −
//   константы pi (π), tau, e; x — текущее значение; «+= 0,5», «-=1», «*=2», «/=4» — от текущего
//   единицы после числа: мм см дм м км in ft · мс с мин ч · ° deg град rad рад turn об · % · г кг т
//   функции (тригонометрия — в градусах): sqrt cbrt abs sin cos tan asin acos atan atan2 hypot
//   round floor ceil trunc min max clamp lerp pow exp ln log log2 sign deg rad; аргументы — через «;» (или «,» без пробела, если запятая не десятичная)
bool eval(const std::string& text, const Ctx& c, double& out, std::string* err = nullptr);
std::string fmtFloat(float x);     // кратчайшая запись, которая читается обратно в то же число float (обычно 7, в худшем случае 9 значащих цифр)
std::string fmtDouble(double x);   // то же для double (до 17 цифр); число, которое точно равно float, — как float
// список чисел: «1; 2,5; 3», «1, 2, 3», «(1, 2, 3)», «Vector3(1, 2, 3)», «1 2 3», «1<Tab>2<Tab>3» (из таблиц); каждая часть — формула
bool parseList(const std::string& text, std::vector<double>& out, const Ctx& c = Ctx(), std::string* err = nullptr);
// цвет: «#RGB», «#RRGGBB», «#RRGGBBAA», «Color(r, g, b[, a])», «r, g, b[, a]» в долях 0–1 или в 0–255
bool parseColor(const std::string& text, float rgba[4]);
std::string hexColor(const float rgba[4], bool alpha);
// цвет абсолютно чёрного тела при температуре kelvin (1000–40000 К): спектр Планка × функции цветового соответствия CIE 1931
// → XYZ → линейный sRGB (D65), нормирован по наибольшей компоненте. srgb = true — в гамме sRGB (как хранятся цвета в сцене)
void kelvinToRGB(double kelvin, float rgb[3], bool srgb = true);
// самотест (вычисления, запись и чтение чисел без потерь); печатает отчёт, возвращает число ошибок
int selfTest(std::string& report);
}
