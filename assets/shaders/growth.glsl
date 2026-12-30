// Quanto a vegetação já brotou em um ponto do mapa, de 0 a 1. O mesmo que vegetation::growth_at.
uniform float uGrowth;          // do planeta inteiro
uniform vec4 uPatches[4];       // manchas dos faróis: centro, até onde brotou, metros até amadurecer

float growth_at(vec2 p)
{
    float here = uGrowth;
    for (int i = 0; i < 4; i++)
        if (uPatches[i].z > 0.0) here = max(here, clamp((uPatches[i].z - distance(p, uPatches[i].xy))/uPatches[i].w, 0.0, 1.0));
    return here;
}
