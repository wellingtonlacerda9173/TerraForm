#version 330
#include "frame.glsl"
#include "valid.glsl"
#include "color.glsl"
// HDR -> tela: oclusão, brilho, exposição, vinheta e correção de tom. Sai com a luminância no alfa,
// que é o que o antisserrilhado compara.

in vec2 uv;
out vec4 finalColor;
uniform sampler2D sceneMap;
uniform sampler2D depthMap;
uniform sampler2D aoMap;
uniform sampler2D bloomMap;
uniform vec3 uAmount;           // oclusão, brilho, vinheta; zero desliga
uniform float uBrightness;      // opção "Brilho" do jogador

// Dos quatro texels de meia resolução em volta, vale quem está na mesma distância que o pixel.
float occlusion()
{
    float d = texelFetch(depthMap, ivec2(gl_FragCoord.xy), 0).r;
    if (d >= 1.0) return 1.0;
    float z = uLens.z*uLens.w/(uLens.w - d*(uLens.w - uLens.z));
    if (z > 80.0) return 1.0;       // o alcance de ssao.fs
    ivec2 last = textureSize(aoMap, 0) - 1;
    vec2 at = uv*vec2(last + 1) - 0.5, f = fract(at);
    float sum = 0.0, weight = 0.0;
    for (int i = 0; i < 4; i++)
    {
        ivec2 o = ivec2(i & 1, i >> 1);
        vec2 s = texelFetch(aoMap, clamp(ivec2(floor(at)) + o, ivec2(0), last), 0).rg;
        vec2 b = mix(1.0 - f, f, vec2(o));
        float w = (b.x*b.y + 0.02)/(abs(s.g - z)/(0.02*z) + 0.05);
        sum += s.r*w;
        weight += w;
    }
    return sum/weight;
}

// Pixel inválido mostra um vizinho que preste, para não ficar nem um ponto preto.
vec3 scene_light()
{
    const ivec2 AROUND[8] = ivec2[8](ivec2(1, 0), ivec2(-1, 0), ivec2(0, 1), ivec2(0, -1), ivec2(3, 3), ivec2(-3, 3), ivec2(3, -3), ivec2(-3, -3));
    ivec2 at = ivec2(gl_FragCoord.xy), last = textureSize(sceneMap, 0) - 1;
    vec3 c = texelFetch(sceneMap, at, 0).rgb;
    for (int i = 0; i < 8 && !is_light(c); i++) c = texelFetch(sceneMap, clamp(at + AROUND[i], ivec2(0), last), 0).rgb;
    return light_or(c, vec3(0.0));
}

void main()
{
    vec3 c = scene_light()*uExposure*uBrightness;
    if (uAmount.x > 0.0)
    {
        // Contato escurece a luz do ambiente, não a do sol: onde já está claro a oclusão pesa menos.
        float ao = mix(occlusion(), 1.0, 0.55*smoothstep(0.25, 1.4, luminance(c)));
        c = light_or(c*mix(1.0, ao, uAmount.x), c);         // oclusão inválida não escurece nada
    }
    if (uAmount.y > 0.0) c += light_or(textureLod(bloomMap, uv, 0.0).rgb, vec3(0.0))*uAmount.y;
    vec2 p = uv*2.0 - 1.0;
    c *= 1.0 - uAmount.z*smoothstep(0.45, 1.9, dot(p, p));
    c = to_srgb(aces(c));
    // Ruído de um degrau antes de virar 8 bits: sem ele o céu liso sai em faixas.
    float grain = fract(52.9829189*fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    finalColor = vec4(c + (grain - 0.5)/255.0, luminance(c));
}
