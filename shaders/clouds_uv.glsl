// панорама облаков (верхняя полусфера): u — азимут, v — корень из угла возвышения: у горизонта, куда чаще смотрят, точек больше
vec2 cloudUV(vec3 rd) { return vec2(atan(rd.z, rd.x) / (2.0 * PI) + 0.5, clamp(sqrt(asin(clamp(rd.y, 0.0, 1.0)) / (0.5 * PI)), 0.004, 0.996)); }
vec3 cloudDir(vec2 uv) { float az = (uv.x - 0.5) * 2.0 * PI, el = uv.y * uv.y * 0.5 * PI; return vec3(cos(el) * cos(az), sin(el), cos(el) * sin(az)); }
