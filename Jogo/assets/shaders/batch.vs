#version 330
#include "frame.glsl"
// Lote do modo imediato (rlBegin/rlVertex): os vértices já chegam no espaço do mundo.

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragNormal;
out vec3 fragOffset;

void main()
{
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    fragNormal = vertexNormal;
    fragOffset = vertexPosition - uCameraPos;
    gl_Position = mvp*vec4(vertexPosition, 1.0);
}
