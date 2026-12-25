#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// копия HDR для преломления прозрачных: rgb — картинка, a — линейная глубина (фон — далеко)
#include "common.glsl"
layout(location = 0) in vec2 vUV; layout(location = 0) out vec4 oCol;
layout(set = 1, binding = 0) uniform sampler2D tHdr; layout(set = 1, binding = 7) uniform sampler2D gDepth;
void main() { float d = texture(gDepth, vUV).r; oCol = vec4(texture(tHdr, vUV).rgb, d > 0.0 ? linDepth(d) : 60000.0); }
