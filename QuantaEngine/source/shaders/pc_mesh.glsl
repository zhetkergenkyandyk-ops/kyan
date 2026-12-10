layout(push_constant) uniform PC {
  uint tAlb, tNrm, tORM, tEm;        // текстуры: альбедо, нормали, AO/шероховатость/металл, свечение
  vec4 albedo;                       // цвет альбедо (линейный) + альфа
  vec4 emission;                     // rgb — свечение·энергия, w — сила карты нормалей
  float rough, metal, alphaCut, ao;  // ao — сила карты AO
  vec4 uvXform;                      // масштаб, смещение UV
  int flags, cascade, pad0, pad1;    // флаги: 1 отсечение по альфе, 2 без освещения, 4 трипланар, 8 цвет вершин
  float rim, rimTint, clearcoat, ccRough;
} pc;
