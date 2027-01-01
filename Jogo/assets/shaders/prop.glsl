// Objeto rígido desenhado em lote (gfx::InstancedModel): cada parte móvel é um osso com peso inteiro, e o lugar
// de cada cópia vem num atributo por instância. Mesma malha dos personagens (skinned.glsl).

layout(location = 0) in vec3 bindPosition;
layout(location = 1) in vec3 bindNormal;
layout(location = 2) in vec2 bindMaterial;      // (material + 0,5)/16 e desgaste
layout(location = 3) in vec4 bindColor;
layout(location = 4) in vec4 boneIds;
layout(location = 6) in vec4 placeRow0;         // espelho de gfx::ModelInstance em src/gfx/instanced.h
layout(location = 7) in vec4 placeRow1;
layout(location = 8) in vec4 placeRow2;
layout(location = 9) in vec4 placeLook;

out float gl_ClipDistance[1];

uniform mat4 mvp;
uniform vec4 uBones[3*64];                      // cada parte em 3 linhas: repouso -> pose
uniform vec3 uOrigin;                           // no mundo; as cópias são dadas em volta dela
uniform float uCut;                             // altura, no modelo, em que a obra parou

mat3x4 part_matrix()
{
    int b = int(boneIds.x + 0.5)*3;
    return mat3x4(uBones[b], uBones[b + 1], uBones[b + 2]);
}
mat3x4 place_matrix() { return mat3x4(placeRow0, placeRow1, placeRow2); }

vec3 prop_point()
{
    vec3 at = vec4(bindPosition, 1.0)*part_matrix();
    gl_ClipDistance[0] = uCut - at.y;
    return vec4(at, 1.0)*place_matrix();
}
vec3 prop_direction(vec3 v) { return vec4(vec4(v, 0.0)*part_matrix(), 0.0)*place_matrix(); }
