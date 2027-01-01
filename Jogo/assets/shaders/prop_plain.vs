#version 330
#include "prop.glsl"
// Caminho simples do motor (gfx::Options::enabled falso): sem bloco Frame. O fragmento é o de skinned_plain.fs.

out vec3 plainColor;

void main()
{
    vec3 n = normalize(prop_direction(bindNormal));
    plainColor = bindColor.rgb*bindColor.a*(0.62 + 0.38*dot(n, normalize(vec3(0.4, 0.8, 0.45))));
    gl_Position = mvp*vec4(prop_point(), 1.0);
}
