#version 330
#include "lighting.glsl"

in vec3 fragOffset;
in vec2 fragUv;
in vec3 fragNormal;
in vec4 fragTangent;
in vec2 fragTone;
uniform sampler2DArray albedoMap;
uniform sampler2D stoneColor;
uniform sampler2D stoneNormal;
out vec4 finalColor;

void main()
{
    vec3 world = uCameraPos + fragOffset;
    vec3 n = unit(fragNormal, vec3(0.0, 1.0, 0.0));
    vec3 t = unit(fragTangent.xyz - n*dot(n, fragTangent.xyz), vec3(0.0)), b = cross(n, t)*fragTangent.w;
    vec2 k = texture(stoneNormal, fragUv).rg*2.0 - 1.0;

    Surface s;
    s.normal = unit(t*k.x + b*k.y + n, n);
    vec3 c = texture(stoneColor, fragUv).rgb;
    c = pow(c, vec3(2.2));
    // Rocha escura e avermelhada, cada pedra num tom, com o pó do chão por cima e na base.
    float light = dot(c, vec3(0.30, 0.59, 0.11));
    c = mix(vec3(light), c, 0.45)*mix(vec3(0.62, 0.44, 0.35), vec3(1.05, 0.74, 0.58), fragTone.x);
    vec3 soil = texture(albedoMap, vec3(world.xz/3.4, 0)).rgb;
    float dust = clamp(0.55*smoothstep(0.45, 0.95, s.normal.y) + 0.8*(1.0 - smoothstep(0.0, 0.07, fragTone.y)), 0.0, 1.0);
    s.albedo = mix(c, soil, dust);
    s.roughness = 0.88;
    s.metallic = 0.0;
    s.ao = mix(0.55, 1.0, smoothstep(0.0, 0.16, fragTone.y));
    s.emissive = vec3(0.0);
    finalColor = vec4(shade(s, world), 1.0);
}
