#version 330
#include "terrain_vertex.glsl"

out vec3 fragOffset;        // do olho ao ponto
out vec3 fragNormal;
out float fragOpen;
out vec2 fragMap;           // coluna do mapa, em metros
out vec2 fragRegion;        // ruído de quilômetro: muda tão devagar que basta um por vértice
uniform sampler2D noiseMap;

void main()
{
    vec3 p = ground_point();
    fragOffset = p - uCameraPos;
    fragNormal = groundNormal.xyz*vec3(uCopy.x, 1.0, uCopy.y);
    fragOpen = groundNormal.w;
    fragMap = ground_map();
    fragRegion = textureLod(noiseMap, fragMap/1430.0 + 0.6, 2.0).rg;
    gl_Position = mvp*vec4(p, 1.0);
}
