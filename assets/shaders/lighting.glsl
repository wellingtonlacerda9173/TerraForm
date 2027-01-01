// Iluminação única do jogo: todo material monta uma Surface e passa por shade(), que soma sol com
// sombra, ambiente, luzes pontuais e névoa. Nenhum módulo repete isso na CPU.
#include "frame.glsl"
#include "color.glsl"
#include "sky.glsl"

struct Surface { vec3 albedo; float roughness; float metallic; vec3 normal; float ao; vec3 emissive; };

uniform sampler2DArrayShadow shadowMap;

const float PI = 3.14159265;

// Média de 5x5 texels em 9 leituras bilineares (Castaño): borda macia sem ruído, que tremeria.
float shadow_filter(int cascade, vec3 p)
{
    vec2 size = vec2(textureSize(shadowMap, 0).xy);
    vec2 at = p.xy*size, base = floor(at + 0.5);
    vec2 f = at + 0.5 - base;
    base = (base - 0.5)/size;
    vec3 uw = vec3(4.0 - 3.0*f.x, 7.0, 1.0 + 3.0*f.x), vw = vec3(4.0 - 3.0*f.y, 7.0, 1.0 + 3.0*f.y);
    vec3 u = vec3((3.0 - 2.0*f.x)/uw.x - 2.0, (3.0 + f.x)/uw.y, f.x/uw.z + 2.0)/size.x;
    vec3 v = vec3((3.0 - 2.0*f.y)/vw.x - 2.0, (3.0 + f.y)/vw.y, f.y/vw.z + 2.0)/size.y;
    float lit = 0.0;
    for (int j = 0; j < 3; j++)
        for (int i = 0; i < 3; i++)
            lit += uw[i]*vw[j]*texture(shadowMap, vec4(base + vec2(u[i], v[j]), float(cascade), p.z));
    return lit/144.0;
}

float sun_shadow(vec3 world_pos, vec3 normal)
{
    if (uShadows <= 0.0) return 1.0;
    // Luz rasante é onde a superfície sombreia a si mesma; ali o ponto sai mais da superfície.
    float push = 0.7 + 1.8*(1.0 - clamp(dot(normal, uSunDir), 0.0, 1.0));
    float lit = 1.0, left = 1.0;        // `left` = quanto a cascata anterior ainda deixou por decidir
    for (int c = 0; c < 2 && left > 0.0; c++)
    {
        vec3 q = (uShadowMatrix[c]*vec4(world_pos + normal*uShadowTexel[c]*push, 1.0)).xyz;
        vec2 e = abs(q.xy - 0.5)*2.0;
        float w = left*(1.0 - smoothstep(0.88, 0.97, max(e.x, e.y)));
        if (w > 0.0) lit += w*(shadow_filter(c, q) - 1.0);
        left -= w;
    }
    return lit;
}

vec3 direct_light(Surface s, vec3 v, vec3 l, vec3 radiance)
{
    float nl = dot(s.normal, l);
    if (nl <= 0.0) return vec3(0.0);
    vec3 h = normalize(v + l);
    float nv = max(dot(s.normal, v), 1e-3), nh = max(dot(s.normal, h), 0.0);
    // Luz na linha do olho (clarão da pistola): arredondado acima de 1, `pow` daria um valor inválido que o
    // brilho espalha pela tela como um quadrado preto.
    float vh = clamp(dot(v, h), 0.0, 1.0);
    float a = max(s.roughness*s.roughness, 0.003), a2 = a*a;
    float t = nh*nh*(a2 - 1.0) + 1.0;
    float d = a2/(PI*t*t);
    float k = a*0.5;
    float g = 0.25/((nv*(1.0 - k) + k)*(nl*(1.0 - k) + k));
    vec3 f0 = mix(vec3(0.04), s.albedo, s.metallic);
    vec3 f = f0 + (1.0 - f0)*pow(1.0 - vh, 5.0);
    return ((1.0 - f)*(1.0 - s.metallic)*s.albedo/PI + min(d*g, 60.0)*f)*radiance*nl;
}

// Hemisfério: céu por cima, luz devolvida pelo chão por baixo. O reflexo usa o ajuste de Karis.
vec3 ambient_light(Surface s, vec3 v)
{
    float nv = max(dot(s.normal, v), 1e-3);
    vec3 diffuse = mix(uGroundAmbient, uSkyAmbient, s.normal.y*0.5 + 0.5);
    vec3 mirror = mix(uGroundAmbient, uSkyAmbient, smoothstep(-0.4, 0.4, reflect(-v, s.normal).y));
    vec3 f0 = mix(vec3(0.04), s.albedo, s.metallic);
    vec4 r = s.roughness*vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float a004 = min(r.x*r.x, exp2(-9.28*nv))*r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04)*a004 + r.zw;
    // Vinco claro não fica cinza-morto: parte da luz presa volta com a cor da superfície.
    vec3 ao = s.ao*mix(vec3(1.0), 1.0 + 0.35*s.albedo, 1.0 - s.ao);
    return diffuse*s.albedo*(1.0 - s.metallic)*ao + mirror*(f0*ab.x + ab.y)*s.ao;
}

vec3 point_lights(Surface s, vec3 v, vec3 world_pos)
{
    vec3 sum = vec3(0.0);
    for (int i = 0; i < uLightCount; i++)
    {
        vec3 l = uLightPos[i].xyz - world_pos;
        float d2 = dot(l, l), f = 1.0 - d2*uLightPos[i].w;
        if (f > 0.0) sum += direct_light(s, v, l*inversesqrt(d2 + 1e-4), uLightColor[i].rgb*(f*f*PI));
    }
    return sum;
}

// Parcela 0..1 da cor que vira névoa: densidade exponencial com a altura, integrada do olho ao ponto.
float fog_amount(vec3 world_pos)
{
    vec3 ray = world_pos - uCameraPos;
    float rise = clamp(uFogFalloff*ray.y, -40.0, 40.0);
    float mean = abs(rise) > 1e-3 ? (1.0 - exp(-rise))/rise : 1.0 - 0.5*rise;
    float eye = exp(-uFogFalloff*max(uCameraPos.y - uFogHeight, -40.0));
    float fog = 1.0 - exp(-uFogDensity*eye*mean*length(ray));
    // O relevo carregado acaba num círculo; some na névoa antes disso para a borda nunca aparecer.
    return max(fog, smoothstep(0.70, 0.97, length(ray.xz)/uHorizon));
}

// O ar entre o olho e o ponto: a meia distância a névoa puxa para o azul-poeira; no fim é o próprio céu.
vec3 through_air(vec3 c, vec3 world_pos)
{
    float fog = fog_amount(world_pos), len = length(world_pos - uCameraPos);
    vec3 d = (world_pos - uCameraPos)/max(len, 1e-3);
    if (fog > 0.001) c = mix(c, sky_color(d)*mix(uHazeTint, vec3(1.0), fog), fog);
    vec4 dust = storm_wall(d, len);
    return mix(c, dust.rgb, dust.a);
}

// Parcela 0..1 que o ar deixa passar, para o que só soma brilho.
float air_clear(vec3 world_pos)
{
    float len = length(world_pos - uCameraPos);
    return (1.0 - fog_amount(world_pos))*(1.0 - storm_wall((world_pos - uCameraPos)/max(len, 1e-3), len).a);
}

vec3 shade(Surface s, vec3 world_pos)
{
    vec3 v = normalize(uCameraPos - world_pos);
    vec3 c = s.emissive + ambient_light(s, v) + point_lights(s, v, world_pos);
    if (uSunColor.r + uSunColor.g + uSunColor.b > 0.0 && dot(s.normal, uSunDir) > 0.0)
        c += direct_light(s, v, uSunDir, uSunColor*PI)*sun_shadow(world_pos, s.normal)*cloud_shadow(world_pos);
    return through_air(c, world_pos);
}
