// Pele de personagem na placa. Espelho de ModelVertex e ModelLook em src/gfx/model.h, e de
// anim::kMaxBones em src/anim/skeleton.h: mudou aqui, muda lá.

layout(location = 0) in vec3 bindPosition;
layout(location = 1) in vec3 bindNormal;
layout(location = 2) in vec2 bindMaterial;      // (material + 0,5)/16 e desgaste
layout(location = 3) in vec4 bindColor;
layout(location = 4) in vec4 boneIds;
layout(location = 5) in vec4 boneWeights;

uniform mat4 mvp;
uniform vec4 uBones[3*64];                      // cada osso em 3 linhas: repouso -> em volta de uOrigin
uniform vec3 uOrigin;                           // no mundo

mat3x4 skin_matrix()
{
    ivec4 b = ivec4(boneIds + 0.5)*3;
    mat3x4 m = mat3x4(0.0);
    for (int i = 0; i < 4; i++)
        m += boneWeights[i]*mat3x4(uBones[b[i]], uBones[b[i] + 1], uBones[b[i] + 2]);
    return m;
}

// Mais perto da origem que do centro do mundo: guarda precisão para o relevo miúdo do material.
vec3 skin_point(mat3x4 m) { return vec4(bindPosition, 1.0)*m; }
