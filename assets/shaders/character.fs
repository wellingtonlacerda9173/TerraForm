#version 330
#include "lighting.glsl"
#include "character_material.glsl"
// Personagem com esqueleto (gfx::Model): a tabela de materiais está em character_material.glsl.

in vec3 fragOffset;
in vec3 fragNormal;
in vec3 fragBind;
in vec3 fragBindNormal;
in vec4 fragColor;
in float fragWear;
flat in int fragMaterial;
uniform vec4 uLook;             // poeira, gelo, fuligem, brilho
out vec4 finalColor;

// O que a viseira espelha: chão, faixa clara do horizonte e céu.
vec3 mirror_world(vec3 d)
{
    vec3 sky = mix(max(uFogColor, uSkyAmbient*0.6), uSkyAmbient*0.8, pow(clamp(d.y, 0.0, 1.0), 0.6));
    vec3 land = uGroundAmbient*mix(1.0, 0.55, clamp(-d.y*2.0, 0.0, 1.0));
    float ridge = 0.03 + 0.030*sin(atan(d.x, d.z)*5.0) + 0.018*sin(atan(d.x, d.z)*13.0 + 1.7);
    return mix(land, sky, smoothstep(ridge - 0.015, ridge + 0.015, d.y));
}

void main()
{
    vec3 n = normalize(gl_FrontFacing ? fragNormal : -fragNormal);
    vec3 world = uCameraPos + fragOffset, v = -normalize(fragOffset);

    // Poeira nova sobe das botas; o que já vem no modelo continua onde está.
    float splash = value_noise(fragBind*13.0)*0.35;
    float dust = uLook.x*(1.0 - smoothstep(0.10, 0.95, fragBind.y + splash - 0.2));
    Surface s = character_surface(fragMaterial, to_linear(fragColor.rgb), fragColor.a, min(fragWear + dust, 1.0),
                                  fragOffset, n, fragBind, normalize(fragBindNormal));

    float grain = value_noise(fragBind*27.0)*0.6 + value_noise(fragBind*140.0)*0.4;
    float rime = uLook.y*smoothstep(0.55, 1.0, grain*0.7 + 0.5*max(s.normal.y, 0.0) + 0.35*uLook.y);
    float soot = uLook.z*smoothstep(0.42, 0.75, value_noise(fragBind*6.5)*0.75 + grain*0.25);
    if (fragMaterial == MAT_EMISSIVE) rime = soot = 0.0;
    s.albedo = mix(s.albedo*(1.0 - 0.85*soot), vec3(0.72, 0.80, 0.88), rime);
    s.roughness = mix(s.roughness, 0.8, max(rime, soot));
    s.metallic *= 1.0 - max(rime, soot);

    if (fragMaterial == MAT_EMISSIVE)
        s.emissive = from_display(fragColor.rgb)*uLook.w/uExposure;
    if (fragMaterial == MAT_GLASS)
    {
        // O ambiente comum é só um degradê; na viseira o céu tem de se reconhecer.
        float nv = max(dot(s.normal, v), 0.0);
        vec3 f = s.albedo + (1.0 - s.albedo)*pow(1.0 - nv, 5.0);
        s.emissive = mirror_world(reflect(-v, s.normal))*f*(0.35 + 0.65*s.ao);
        s.ao = 0.0;
    }
    finalColor = vec4(shade(s, world), 1.0);
}
