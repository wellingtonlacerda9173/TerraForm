#version 330
#include "frame.glsl"
#include "valid.glsl"
#include "color.glsl"
// Redução pela metade com 13 leituras (Jimenez). A primeira também separa o que passa do branco, e é a barreira:
// daqui para baixo cada texel cobre mais tela, e um valor inválido tomaria centenas de pixels.

in vec2 uv;
out vec3 finalColor;
uniform sampler2D sourceMap;
uniform float uThreshold;       // > 0 só na primeira redução

vec3 tap(vec2 at)
{
    vec3 c = textureLod(sourceMap, at, 0.0).rgb;
    if (uThreshold <= 0.0) return c;
    c = light_or(c, vec3(0.0))*uExposure;
    float top = max(c.r, max(c.g, c.b));
    float knee = clamp(top - 0.5*uThreshold, 0.0, uThreshold);
    c *= max(knee*knee/(2.0*uThreshold), top - uThreshold)/max(top, 1e-4);
    return c/(1.0 + 0.25*luminance(c));     // um pixel muito claro não vira mancha piscando
}

void main()
{
    vec2 t = 1.0/vec2(textureSize(sourceMap, 0));
    vec3 inner = tap(uv + vec2(-t.x, -t.y)) + tap(uv + vec2(t.x, -t.y)) + tap(uv + vec2(-t.x, t.y)) + tap(uv + vec2(t.x, t.y));
    if (uThreshold > 0.0) { finalColor = inner*0.25; return; }
    t *= 2.0;
    vec3 corners = tap(uv + vec2(-t.x, -t.y)) + tap(uv + vec2(t.x, -t.y)) + tap(uv + vec2(-t.x, t.y)) + tap(uv + vec2(t.x, t.y));
    vec3 sides = tap(uv + vec2(-t.x, 0.0)) + tap(uv + vec2(t.x, 0.0)) + tap(uv + vec2(0.0, -t.y)) + tap(uv + vec2(0.0, t.y));
    finalColor = inner*0.125 + tap(uv)*0.125 + sides*0.0625 + corners*0.03125;
}
