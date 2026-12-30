#version 330
#include "lighting.glsl"
#include "character_material.glsl"
// Objetos de engenharia (gfx::InstancedModel). Mesmos materiais dos personagens, e mais dois vidros.

const int MAT_WINDOW = 9;       // vidro com uma sala acesa atrás
const int MAT_PANE = 10;        // vidro que se atravessa com os olhos: só no passe transparente

in vec3 fragOffset;
in vec3 fragNormal;
in vec3 fragBind;
in vec3 fragBindNormal;
in vec3 fragBindRay;
in vec4 fragColor;
in float fragWear;
flat in int fragMaterial;
flat in vec4 fragLook;          // poeira, gelo, fuligem, brilho
out vec4 finalColor;

// O que o vidro espelha: chão, faixa clara do horizonte e céu.
vec3 mirror_world(vec3 d)
{
    vec3 sky = mix(max(uFogColor, uSkyAmbient*0.6), uSkyAmbient*0.8, pow(clamp(d.y, 0.0, 1.0), 0.6));
    vec3 land = uGroundAmbient*mix(1.0, 0.55, clamp(-d.y*2.0, 0.0, 1.0));
    return mix(land, sky, smoothstep(-0.02, 0.03, d.y));
}

// A sala: o olhar atravessa o vidro e para na parede do fundo, a 1,5 m. Armários, divisórias e uma luminária, no
// lugar certo de qualquer ângulo. De longe sobra só a cor média.
float room(vec3 p, vec3 n, vec3 ray, float px)
{
    vec3 d = normalize(ray);
    vec3 side = normalize(cross(vec3(0.0, 1.0, 0.0), n) + vec3(1e-4, 0.0, 0.0)), up = cross(n, side);
    vec3 back = p + d*(1.5/max(-dot(d, n), 0.12));
    vec2 q = vec2(dot(back, side), dot(back, up));
    vec2 cell = floor(q*vec2(1.7, 2.6)), f = fract(q*vec2(1.7, 2.6));
    float h = hash13(vec3(cell, 7.0));
    float gap = smoothstep(0.0, 0.06, f.x)*smoothstep(0.0, 0.08, f.y);
    float wall = (0.30 + 0.45*h)*mix(0.45, 1.0, gap) + 1.6*step(0.84, h)*smoothstep(0.25, 0.35, f.y)*smoothstep(0.75, 0.65, f.y);
    return mix(0.62, wall, still_visible(0.5, px*4.0));
}

void main()
{
    vec3 n = normalize(gl_FrontFacing ? fragNormal : -fragNormal);
    vec3 world = uCameraPos + fragOffset, v = -normalize(fragOffset), bindNormal = normalize(fragBindNormal);
    bool glass = fragMaterial == MAT_GLASS || fragMaterial == MAT_WINDOW || fragMaterial == MAT_PANE;

    float splash = value_noise(fragBind*5.0)*0.5;
    float dust = fragLook.x*(1.0 - smoothstep(0.1, 1.4, fragBind.y + splash - 0.2));
    vec3 base = to_linear(fragColor.rgb);
    if (fragMaterial == MAT_WINDOW) base = vec3(0.045, 0.052, 0.060);
    Surface s = character_surface(glass ? MAT_GLASS : fragMaterial, base, fragColor.a, min(fragWear + dust, 1.0),
                                  fragOffset, n, fragBind, bindNormal);

    float grain = value_noise(fragBind*27.0)*0.6 + value_noise(fragBind*140.0)*0.4;
    float rime = fragLook.y*smoothstep(0.55, 1.0, grain*0.7 + 0.5*max(s.normal.y, 0.0) + 0.35*fragLook.y);
    float soot = fragLook.z*smoothstep(0.30, 0.70, value_noise(fragBind*3.5)*0.7 + grain*0.3);
    if (fragMaterial == MAT_EMISSIVE) rime = soot = 0.0;
    s.albedo = mix(s.albedo*(1.0 - 0.85*soot), vec3(0.72, 0.80, 0.88), rime);
    s.roughness = mix(s.roughness, 0.8, max(rime, soot));
    s.metallic *= 1.0 - max(rime, soot);

    if (fragMaterial == MAT_EMISSIVE) s.emissive = from_display(fragColor.rgb)*fragLook.w/uExposure;
    if (glass)
    {
        // O ambiente comum é só um degradê; no vidro o céu tem de se reconhecer.
        vec3 f = s.albedo + (1.0 - s.albedo)*pow(1.0 - max(dot(s.normal, v), 0.0), 5.0);
        s.emissive = mirror_world(reflect(-v, s.normal))*f*(0.35 + 0.65*s.ao);
        if (fragMaterial == MAT_WINDOW)
            s.emissive += from_display(fragColor.rgb)*room(fragBind, bindNormal, fragBindRay, length(fwidth(fragBind)))
                          *fragLook.w*(1.0 - soot)/uExposure;
        s.ao = 0.0;
    }
    float opacity = 1.0;
    if (fragMaterial == MAT_PANE)
    {
        opacity = mix(0.16, 0.90, pow(1.0 - max(dot(s.normal, v), 0.0), 3.0)) + 0.5*max(rime, soot);
        s.emissive /= max(opacity, 0.3);        // o reflexo não enfraquece com a transparência
    }
    finalColor = vec4(shade(s, world), min(opacity, 1.0));
}
