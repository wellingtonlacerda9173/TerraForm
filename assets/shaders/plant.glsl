#include "growth.glsl"
// Planta: modelo repetido por instância (PlantSpot em src/terrain/plants.h). Os três níveis de detalhe viram um no
// outro aqui: cada folha tem o tamanho que terá no fim de cada nível, e as que somem encolhem até lá
// (tools/plantas/malha.py). A troca de malha acontece com as duas iguais.

layout(location = 0) in vec3 vertexPosition;
layout(location = 1) in vec2 vertexTexCoord;
layout(location = 2) in vec3 vertexNormal;
layout(location = 3) in vec4 vertexColor;       // quanto balança, tom, oclusão, folha
layout(location = 4) in vec4 vertexTangent;     // desde o pivô da folha; w = os dois tamanhos
layout(location = 10) in vec3 plantPlace;
layout(location = 11) in vec4 plantLook;        // giro, tamanho/64, tom, quando brota
layout(location = 12) in vec2 plantLean;        // inclinação do chão em x e z
layout(location = 13) in float plantRank;       // quanto do alcance ela dura

uniform mat4 mvp;
uniform vec4 uLod;              // fim dos dois primeiros níveis, alcance, duração do broto
uniform vec4 uWind;             // rumo em x e z, força, altura do modelo
uniform vec3 uWalker;           // pés do jogador

const float kTurn = 6.2831853;
const float kPace = kTurn/5000.0;               // uTime dá a volta em 5000 s: só múltiplos inteiros

struct PlantVertex { vec3 at, normal; float tone, open, leaf, height; };

// Do nada (broto) ao tamanho adulto, e encolhendo no fim do alcance.
float plant_scale(float dist, float rank)
{
    float grown = 1.0;
    if (plantLook.w > 0.0) grown = clamp((growth_at(plantPlace.xz) - plantLook.w)/uLod.w, 0.0, 1.0);
    float reach = uLod.z*(0.42 + 0.58*rank);
    grown = grown*(2.0 - grown);                // brota depressa, amadurece devagar
    return plantLook.y*(255.0/64.0)*grown*(1.0 - smoothstep(0.78*reach, reach, dist));
}

PlantVertex plant_vertex()
{
    float dist = distance(plantPlace, uCameraPos);
    float size = plant_scale(dist, plantRank);
    vec3 p = vertexPosition;
    // Níveis de detalhe.
    float packed_sizes = vertexTangent.w, second = floor(packed_sizes/256.0)/20.0, first = mod(packed_sizes, 256.0)/20.0;
    float leaf_size = mix(1.0, first, smoothstep(0.45*uLod.x, 0.96*uLod.x, dist));
    leaf_size = mix(leaf_size, second, smoothstep(uLod.x + 0.35*(uLod.y - uLod.x), uLod.x + 0.97*(uLod.y - uLod.x), dist));
    p += vertexTangent.xyz*(leaf_size - 1.0);

    float c = cos(plantLook.x*kTurn), s = sin(plantLook.x*kTurn);
    mat3 turn = mat3(c, 0.0, -s, 0.0, 1.0, 0.0, s, 0.0, c);
    p = turn*p*size;
    vec3 n = turn*vertexNormal;
    // Rente ao chão: a planta inteira se inclina com ele.
    vec3 up = vec3(plantLean.x, sqrt(max(1.0 - dot(plantLean, plantLean), 0.05)), plantLean.y);
    vec3 ax = normalize(vec3(up.y, -up.x, 0.0)), az = cross(ax, up);
    p = ax*p.x + up*p.y + az*p.z;
    n = ax*n.x + up*n.y + az*n.z;

    // Vento: rajadas que correm pelo campo, o balanço da planta e o tremor da folha.
    float flex = vertexColor.r, tall = uWind.w*size;
    vec2 place = plantPlace.xz;
    float gust = 0.5 + 0.5*sin(kPace*700.0*uTime - dot(place, vec2(0.11, 0.05)) + 1.7*sin(dot(place, vec2(-0.031, 0.047))));
    float sway = sin(kPace*1500.0*uTime - dot(place, vec2(0.31, 0.22)) + 6.0*plantLook.x);
    float flutter = sin(kPace*4600.0*uTime + 9.0*plantLook.z + 14.0*vertexColor.g + dot(vertexPosition, vec3(3.0, 2.0, 4.0)));
    float force = 0.18 + 0.82*uWind.z;
    float bend = force*(0.30*uWind.z + (0.20 + 0.25*uWind.z)*gust + 0.10*sway);
    vec2 push = uWind.xy*bend + vec2(-uWind.y, uWind.x)*0.06*force*sway;
    push += vec2(flutter, sin(1.3 + 6.0*vertexColor.g + kPace*3900.0*uTime))*0.022*(0.35 + 1.4*uWind.z);
    // Quem passa abre caminho no que é baixo.
    vec2 away = plantPlace.xz + p.xz - uWalker.xz;
    float near_walker = (1.0 - smoothstep(0.15, 0.75, length(away)))*step(abs(plantPlace.y - uWalker.y), 1.2)*(1.0 - smoothstep(0.7, 1.3, tall));
    push += normalize(away + 1e-4)*near_walker*0.75;
    vec2 shift = push*flex*tall;
    p.xz += shift;
    p.y -= dot(shift, shift)*0.5/max(tall, 0.05);

    PlantVertex v;
    v.at = plantPlace + p;
    v.normal = normalize(n);
    v.tone = plantLook.z*0.62 + vertexColor.g*0.38;
    v.open = vertexColor.b;
    v.leaf = vertexColor.a;
    v.height = p.y;
    return v;
}
