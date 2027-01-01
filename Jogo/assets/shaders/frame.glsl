// Variáveis do quadro, iguais para todo shader. Espelho de FrameBlock em src/gfx/gfx.cpp: mudou aqui,
// muda lá. Direções e posições no mundo (metros); cores lineares, na escala em que uExposure se aplica.
layout(std140) uniform Frame
{
    mat4 uViewProj;
    mat4 uInvViewProj;
    mat4 uShadowMatrix[2];      // mundo -> (u, v, profundidade) de cada cascata
    vec3 uCameraPos;
    float uTime;                // dá a volta em gfx::kTimeLoop (5000 s)
    vec3 uSunDir;               // aponta PARA o sol; de noite, para a lua
    float uExposure;
    vec3 uSunColor;             // zero dentro da base: lá quem ilumina são as luminárias
    float uShadows;             // 0 quando o quadro não tem mapa de sombra
    vec3 uSkyAmbient;
    float uFogDensity;          // por metro, na altura uFogHeight
    vec3 uGroundAmbient;
    float uFogHeight;
    vec3 uHazeTint;             // tom da névoa a meia distância; no fim ela tem a cor do céu
    float uFogFalloff;          // quanto a névoa rareia por metro de altura
    vec4 uLens;                 // tangente do meio-campo em x e em y, plano perto, plano longe
    vec2 uResolution;           // da cena, não da janela
    vec2 uShadowTexel;          // metros por texel de cada cascata
    float uHorizon;             // distância em que o relevo carregado acaba
    int uLightCount;
    float uWet;                 // chão molhado de chuva, 0..1
    float uUnused0;
    vec3 uSkySun;               // o sol de verdade, mesmo abaixo do horizonte
    float uSkyHaze;             // quanto a cor do horizonte sobe
    vec3 uSkyZenith;
    float uSkyHaloWidth;
    vec3 uSkyHorizon;
    float uSkyClouds;           // parte do céu com cúmulos
    vec3 uSkyGlow;              // clarão largo do lado do sol
    float uUnused1;
    vec3 uSkyHalo;              // em volta do sol
    float uUnused2;
    vec2 uCloudDrift;
    vec2 uUnused3;
    vec3 uStormColor;
    float uStormDensity;        // da parede de poeira, por metro; 0 = não há
    vec2 uStormDir;             // para onde ela anda
    float uStormGap;            // metros do olho até ela; negativo = o olho já está dentro
    float uStormTop;            // altura, a partir de uFogHeight
    vec4 uLightPos[16];         // w = 1/raio²
    vec4 uLightColor[16];
};
