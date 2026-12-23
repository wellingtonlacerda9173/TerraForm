// Variáveis do quadro, iguais para todo shader. Espelho de FrameBlock em src/gfx/gfx.cpp: mudou aqui,
// muda lá. Direções e posições no mundo (metros); cores lineares, na escala em que uExposure se aplica.
layout(std140) uniform Frame
{
    mat4 uViewProj;
    mat4 uInvViewProj;
    mat4 uShadowMatrix[2];      // mundo -> (u, v, profundidade) de cada cascata
    vec3 uCameraPos;
    float uTime;
    vec3 uSunDir;               // aponta PARA o sol; de noite, para a lua
    float uExposure;
    vec3 uSunColor;             // zero dentro da base: lá quem ilumina são as luminárias
    float uShadows;             // 0 quando o quadro não tem mapa de sombra
    vec3 uSkyAmbient;
    float uFogDensity;          // por metro, na altura uFogHeight
    vec3 uGroundAmbient;
    float uFogHeight;
    vec3 uFogColor;
    float uFogFalloff;          // quanto a névoa rareia por metro de altura
    vec4 uLens;                 // tangente do meio-campo em x e em y, plano perto, plano longe
    vec2 uResolution;           // da cena, não da janela
    vec2 uShadowTexel;          // metros por texel de cada cascata
    float uHorizon;             // distância em que o relevo carregado acaba
    int uLightCount;
    vec4 uLightPos[16];         // w = 1/raio²
    vec4 uLightColor[16];
};
