#version 330
#include "skinned.glsl"
// Caminho simples do motor (gfx::Options::enabled falso): sem bloco Frame.

out vec3 plainColor;

void main()
{
    mat3x4 m = skin_matrix();
    vec3 n = normalize(vec4(bindNormal, 0.0)*m);
    plainColor = bindColor.rgb*bindColor.a*(0.62 + 0.38*dot(n, normalize(vec3(0.4, 0.8, 0.45))));
    gl_Position = mvp*vec4(skin_point(m), 1.0);
}
