#version 330
#include "lighting.glsl"
#include "plant.glsl"
// A luz é por vértice: são muitas folhas pequenas, e o fragmento só lê a textura. A folha não é uma parede: recebe
// luz dos dois lados e deixa passar parte dela.

out vec2 fragUv;
out vec3 fragLight;             // luz vezes o tom da planta
out float fragNear;             // 0 colada na câmera, onde a folha se desfaz
out vec4 fragAir;               // o ar até o olho: soma, e quanto da cor passa

// A sombra em uma leitura por cascata: por vértice, a borda macia do sun_shadow não se veria.
float leaf_shadow(vec3 at)
{
    if (uShadows <= 0.0) return 1.0;
    float lit = 1.0, left = 1.0;
    for (int c = 0; c < 2 && left > 0.0; c++)
    {
        vec3 q = (uShadowMatrix[c]*vec4(at + uSunDir*uShadowTexel[c]*1.6, 1.0)).xyz;
        vec2 e = abs(q.xy - 0.5)*2.0;
        float w = left*(1.0 - smoothstep(0.88, 0.97, max(e.x, e.y)));
        if (w > 0.0) lit += w*(texture(shadowMap, vec4(q.xy, float(c), q.z)) - 1.0);
        left -= w;
    }
    return lit;
}

void main()
{
    PlantVertex v = plant_vertex();
    gl_Position = mvp*vec4(v.at, 1.0);
    fragUv = vertexTexCoord;
    fragNear = smoothstep(0.5, 1.7, distance(v.at, uCameraPos));

    vec3 to_eye = normalize(uCameraPos - v.at);
    vec3 light = mix(uGroundAmbient, uSkyAmbient, v.normal.y*0.5 + 0.5)*v.open;
    if (uSunColor.r + uSunColor.g + uSunColor.b > 0.0)
    {
        float facing = dot(v.normal, uSunDir);
        float front = mix(max(facing, 0.0), clamp(facing*0.65 + 0.35, 0.0, 1.0), v.leaf);
        float through = v.leaf*0.55*pow(clamp(-dot(to_eye, uSunDir), 0.0, 1.0), 3.0)*(0.4 + 0.6*v.open);
        float lit = leaf_shadow(v.at);
        light += uSunColor*(front*mix(1.0, v.open, 0.45) + through)*lit*cloud_shadow(v.at);
    }
    for (int i = 0; i < uLightCount; i++)
    {
        vec3 l = uLightPos[i].xyz - v.at;
        float f = 1.0 - dot(l, l)*uLightPos[i].w;
        if (f > 0.0) light += uLightColor[i].rgb*f*f*(0.5 + 0.5*dot(v.normal, unit(l, v.normal)))*v.open;
    }
    // Do verde fechado e frio ao claro e seco.
    vec3 tone = mix(vec3(0.76, 0.88, 0.80), vec3(1.14, 1.10, 0.84), v.tone);
    fragLight = light*mix(vec3(0.75 + 0.5*v.tone), tone, v.leaf);
    fragLight *= mix(1.0, 0.80, uWet);
    fragAir = vec4(through_air(vec3(0.0), v.at), air_clear(v.at));
}
