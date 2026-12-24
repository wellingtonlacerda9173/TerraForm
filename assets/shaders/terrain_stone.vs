#version 330
#include "frame.glsl"
// Pedra solta: modelo da raylib repetido por instância (Instance em src/terrain/rock_draw.h).

layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec2 vertexTexCoord;
layout(location = 2) in vec3 vertexNormal;
layout(location = 4) in vec4 vertexTangent;
layout(location = 10) in vec4 stonePlace;       // onde e giro
layout(location = 11) in vec2 stoneSize;        // escala e tom
uniform mat4 mvp;

out vec3 fragOffset;
out vec2 fragUv;
out vec3 fragNormal;
out vec4 fragTangent;
out vec2 fragTone;                              // tom e altura na pedra

void main()
{
    float c = cos(stonePlace.w), s = sin(stonePlace.w);
    mat3 turn = mat3(c, 0.0, -s, 0.0, 1.0, 0.0, s, 0.0, c);
    vec3 p = stonePlace.xyz + turn*vertexPosition*stoneSize.x;
    fragOffset = p - uCameraPos;
    fragUv = vertexTexCoord;
    fragNormal = turn*vertexNormal;
    fragTangent = vec4(turn*vertexTangent.xyz, vertexTangent.w);
    fragTone = vec2(stoneSize.y, vertexPosition.y*stoneSize.x);
    gl_Position = mvp*vec4(p, 1.0);
}
