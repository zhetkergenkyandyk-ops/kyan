#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
#include "common.glsl"
layout(push_constant) uniform PC { vec2 scale, trans; uint tex; uint flags; } pc;
layout(location = 0) in vec2 vUV; layout(location = 1) in vec4 vCol; layout(location = 0) out vec4 oCol;
void main() { vec4 t = texture(TEX(pc.tex), vUV); if ((pc.flags & 1u) != 0u) t.a = 1.0; oCol = vCol * t; }
