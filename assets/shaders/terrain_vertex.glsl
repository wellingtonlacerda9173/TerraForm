#include "frame.glsl"
// Vértice do terreno. Espelho de GroundVertex em src/terrain/block.h: mudou aqui, muda lá.

layout(location = 0) in vec2 groundHeight;      // neste nível e no seguinte ao último em que o vértice existe
layout(location = 1) in vec4 groundNormal;      // e oclusão
layout(location = 2) in vec4 groundPlace;       // meia-grade dentro do bloco, bloco

uniform mat4 mvp;
uniform int uLevel;             // 0 a 4: passo de 0,5 m a 8 m
uniform vec2 uSlide;            // distâncias em que o nível começa a virar o seguinte e em que termina
uniform vec4 uCopy;             // escala e deslocamento: fora do mapa o mundo se repete espelhado

vec2 ground_map() { return groundPlace.zw*32.0 + groundPlace.xy*0.5; }

// Ponto no mundo, já deslizado para o nível seguinte conforme a distância da câmera. A distância usa a
// altura original, que é igual nos dois blocos que dividem uma borda: por isso não abre fresta.
vec3 ground_point()
{
    ivec2 g = ivec2(groundPlace.xy + 0.5);
    int bits = g.x | g.y;
    int own = (bits & 1) != 0 ? 0 : (bits & 2) != 0 ? 1 : (bits & 4) != 0 ? 2 : (bits & 8) != 0 ? 3 : 4;
    vec2 at = ground_map()*uCopy.xy + uCopy.zw;
    float k = clamp((distance(vec3(at.x, groundHeight.x, at.y), uCameraPos) - uSlide.x)/(uSlide.y - uSlide.x), 0.0, 1.0);
    // Do nível 2 para o 3 troca-se de malha, e todos os vértices deslizam.
    bool slides = own == uLevel || uLevel == 2;
    return vec3(at.x, slides ? mix(groundHeight.x, groundHeight.y, k) : groundHeight.x, at.y);
}
