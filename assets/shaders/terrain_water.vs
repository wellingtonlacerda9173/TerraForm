#version 330
#include "frame.glsl"
// Água: mesmo vértice do solo, com a fundura no lugar da altura do nível seguinte.

layout(location = 0) in vec2 waterHeight;       // superfície e fundura
layout(location = 2) in vec4 groundPlace;
uniform mat4 mvp;
uniform vec4 uCopy;
out vec3 fragOffset;
out float fragDepth;
out vec2 fragMap;

void main()
{
    fragMap = groundPlace.zw*32.0 + groundPlace.xy*0.5;
    vec2 at = fragMap*uCopy.xy + uCopy.zw;
    vec3 p = vec3(at.x, waterHeight.x, at.y);
    fragOffset = p - uCameraPos;
    fragDepth = waterHeight.y;
    gl_Position = mvp*vec4(p, 1.0);
}
