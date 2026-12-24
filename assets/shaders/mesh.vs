#version 330
#include "frame.glsl"
// Malha estática desenhada com DrawMesh.

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 matNormal;
out vec2 fragTexCoord;
out vec4 fragColor;
out vec3 fragNormal;
out vec3 fragOffset;

void main()
{
    fragTexCoord = vertexTexCoord;
    fragColor = vertexColor;
    fragNormal = mat3(matNormal)*vertexNormal;
    fragOffset = (matModel*vec4(vertexPosition, 1.0)).xyz - uCameraPos;
    gl_Position = mvp*vec4(vertexPosition, 1.0);
}
