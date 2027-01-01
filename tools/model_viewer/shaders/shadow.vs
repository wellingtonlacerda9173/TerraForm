#version 330

// Passada de sombra do personagem: só profundidade, com o mesmo skinning de character.vs.

#define MAX_BONES 64

in vec3 vertexPosition;
in vec4 vertexBoneIds;
in vec4 vertexBoneWeights;

uniform mat4 mvp;
uniform mat4 boneMatrices[MAX_BONES];

void main()
{
    mat4 skin = boneMatrices[int(vertexBoneIds.x)]*vertexBoneWeights.x
              + boneMatrices[int(vertexBoneIds.y)]*vertexBoneWeights.y
              + boneMatrices[int(vertexBoneIds.z)]*vertexBoneWeights.z
              + boneMatrices[int(vertexBoneIds.w)]*vertexBoneWeights.w;
    gl_Position = mvp*skin*vec4(vertexPosition, 1.0);
}
