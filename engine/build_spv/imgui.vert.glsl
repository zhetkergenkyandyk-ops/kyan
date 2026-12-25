#version 460
#extension GL_GOOGLE_include_directive : require
#line 1
// интерфейс Dear ImGui: пиксели → NDC
layout(location = 0) in vec2 aPos; layout(location = 1) in vec2 aUV; layout(location = 2) in vec4 aCol;
layout(push_constant) uniform PC { vec2 scale, trans; uint tex; uint flags; } pc;
layout(location = 0) out vec2 vUV; layout(location = 1) out vec4 vCol;
void main() { vUV = aUV; vCol = aCol; gl_Position = vec4(aPos * pc.scale + pc.trans, 0, 1); }
