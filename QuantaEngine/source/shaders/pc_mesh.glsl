// Экземпляры сеток: матрицы и материал каждого объекта — в буфере (привязка 24), порядок прохода — в remap (25).
// Одинаковые сетки рисуются одним вызовом (инстансинг), даже если материалы у объектов разные.
struct Inst {
  mat4 M; mat4 P;                    // матрица мира и прошлого кадра
  vec4 tint;
  uvec4 tex;                         // текстуры: альбедо, нормали, AO/шероховатость/металл, свечение
  vec4 albedo;                       // цвет альбедо (линейный) + альфа
  vec4 emission;                     // rgb — свечение·энергия, w — сила карты нормалей
  vec4 rmac;                         // шероховатость, металл, порог альфы, сила карты AO
  vec4 uvXform;                      // масштаб, смещение UV
  ivec4 flags;                       // x: 1 отсечение по альфе, 2 без освещения, 4 трипланар, 8 цвет вершин
};
layout(std430, set = 1, binding = 24) readonly buffer Insts { Inst inst[]; };
layout(std430, set = 1, binding = 25) readonly buffer Remap { uint remap[]; };
layout(push_constant) uniform PC { mat4 vp; vec4 lightPos; } pc;   // тени: матрица света; lightPos.w > 0 — точечный (глубина линейная)
