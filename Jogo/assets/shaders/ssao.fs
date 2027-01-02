#version 330
#include "frame.glsl"
#include "valid.glsl"
// Oclusão de contato em meia resolução: quanto do espaço à volta de cada ponto está tapado por
// geometria próxima. Sai junto a distância, para o desfoque não vazar pela silhueta.

in vec2 uv;
out vec2 finalColor;
uniform sampler2D depthMap;

const float RADIUS = 0.9;       // metros
const float STRENGTH = 2.2;
const int SAMPLES = 8;
const float BAYER[16] = float[16](0.0, 8.0, 2.0, 10.0, 12.0, 4.0, 14.0, 6.0, 3.0, 11.0, 1.0, 9.0, 15.0, 7.0, 13.0, 5.0);

vec3 view_pos(vec2 at)
{
    // Meio do texel lido: em meia resolução `at` cai na divisa de dois, e o arredondamento saía em listras.
    at = (floor(at*uResolution + 0.01) + 0.5)/uResolution;
    float z = uLens.z*uLens.w/(uLens.w - textureLod(depthMap, at, 0.0).r*(uLens.w - uLens.z));
    return vec3((at*2.0 - 1.0)*uLens.xy*z, z);
}

void main()
{
    vec3 p = view_pos(uv);
    float fade = 1.0 - smoothstep(40.0, 80.0, p.z);
    if (fade <= 0.0) { finalColor = vec2(1.0, p.z); return; }

    // Entre os dois vizinhos de cada eixo vale o mais próximo em profundidade: o outro é outra peça.
    vec2 t = 1.0/uResolution;
    vec3 l = p - view_pos(uv - vec2(t.x, 0.0)), r = view_pos(uv + vec2(t.x, 0.0)) - p;
    vec3 d = p - view_pos(uv - vec2(0.0, t.y)), u = view_pos(uv + vec2(0.0, t.y)) - p;
    vec3 n = unit(cross(abs(l.z) < abs(r.z) ? l : r, abs(d.z) < abs(u.z) ? d : u), vec3(0.0, 0.0, -1.0));
    if (dot(n, p) > 0.0) n = -n;

    // O giro se repete em ladrilhos de 4x4 e o desfoque seguinte é de 4x4: apaga o padrão por inteiro.
    ivec2 cell = ivec2(gl_FragCoord.xy) & 3;
    float turn = (BAYER[cell.y*4 + cell.x] + 0.5)/16.0;
    float reach = min(0.5*RADIUS/(p.z*uLens.y), 0.15);
    float bias = 0.015 + 0.0012*p.z, sum = 0.0;
    for (int i = 0; i < SAMPLES; i++)
    {
        float k = (float(i) + turn)/float(SAMPLES), a = float(i)*2.39996 + turn*6.28318;
        vec3 q = view_pos(uv + vec2(cos(a)*uLens.y/uLens.x, sin(a))*k*reach) - p;
        float d2 = dot(q, q);
        sum += max(1.0 - d2/(RADIUS*RADIUS), 0.0)*max(dot(q, n) - bias, 0.0)/sqrt(d2 + 1e-4);
    }
    finalColor = vec2(1.0 - fade*min(sum*STRENGTH/float(SAMPLES), 0.85), p.z);
}
