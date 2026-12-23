#version 330

// Personagem com esqueleto, skinning na GPU no padrão do raylib 5.5.
// Convenção por vértice: ver tools/characters/README.md.

#define MAX_BONES 64

in vec3 vertexPosition;
in vec2 vertexTexCoord;
in vec3 vertexNormal;
in vec4 vertexColor;
in vec4 vertexBoneIds;
in vec4 vertexBoneWeights;

uniform mat4 mvp;
uniform mat4 matModel;
uniform mat4 boneMatrices[MAX_BONES];

out vec3 fragPosition;     // mundo
out vec3 fragNormal;       // mundo
out vec3 fragBindPosition; // pose de ligação: prende o micro-relevo ao corpo quando ele se move
out vec3 fragBindNormal;
out vec4 fragColor;
out float fragWear;
flat out int fragMaterial;

void main()
{
    mat4 skin = boneMatrices[int(vertexBoneIds.x)]*vertexBoneWeights.x
              + boneMatrices[int(vertexBoneIds.y)]*vertexBoneWeights.y
              + boneMatrices[int(vertexBoneIds.z)]*vertexBoneWeights.z
              + boneMatrices[int(vertexBoneIds.w)]*vertexBoneWeights.w;
    vec4 local = skin*vec4(vertexPosition, 1.0);

    fragPosition = vec3(matModel*local);
    fragNormal = mat3(matModel)*mat3(skin)*vertexNormal;
    fragBindPosition = vertexPosition;
    fragBindNormal = vertexNormal;
    fragColor = vertexColor;
    fragWear = vertexTexCoord.y;
    fragMaterial = int(vertexTexCoord.x*16.0);
    gl_Position = mvp*local;
}
