#version 330
#include "color.glsl"
// Caminho simples do motor (gfx::Options::enabled falso): sem bloco Frame, sem sombra e sem névoa.

in vec3 fragNormal;
in vec2 fragMap;
uniform sampler2D soilMapA;
uniform sampler2D soilMapB;
uniform sampler2D surfaceMap;
out vec4 finalColor;

void main()
{
    vec2 uv = (fragMap + 0.5)/vec2(textureSize(surfaceMap, 0));
    vec4 a = texture(soilMapA, uv), b = texture(soilMapB, uv), s = texture(surfaceMap, uv);
    vec3 c = vec3(0.54, 0.32, 0.22)*max(0.0, 1.0 - dot(a, vec4(1.0)) - dot(b, vec4(1.0)));
    c += vec3(0.67, 0.45, 0.29)*a.r + vec3(0.51, 0.30, 0.22)*a.g + vec3(0.82, 0.84, 0.89)*a.b + vec3(0.59, 0.69, 0.77)*a.a;
    c += vec3(0.24, 0.22, 0.20)*b.r + vec3(0.37, 0.39, 0.21)*b.g + vec3(0.32, 0.21, 0.15)*b.b + vec3(1.0, 0.45, 0.12)*b.a;
    c = mix(c, vec3(0.20, 0.36, 0.46), s.a);
    finalColor = vec4(c*(0.55 + 0.45*dot(normalize(fragNormal), normalize(vec3(0.4, 0.8, 0.45)))), 1.0);
}
