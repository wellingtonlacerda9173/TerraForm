// Iluminação do visualizador. No jogo, `assets/shaders/lighting.glsl` ocupa o lugar deste arquivo:
// o contrato é o mesmo (struct Surface e shade()), e character_material.glsl não muda.

struct Surface { vec3 albedo; float roughness; float metallic; vec3 normal; float ao; vec3 emissive; };

uniform vec3 cameraPosition;
uniform vec3 sunDirection;    // aponta PARA o sol
uniform vec3 sunColor;
uniform vec3 rimDirection;
uniform vec3 rimColor;
uniform vec3 skyZenith;
uniform vec3 skyHorizon;
uniform vec3 groundColor;
uniform mat4 shadowMatrix;
uniform sampler2D shadowMap;
uniform float shadowTexel;    // 1/resolução

const float PI = 3.14159265;

vec3 to_linear(vec3 c) { return mix(c/12.92, pow((c + 0.055)/1.055, vec3(2.4)), step(0.04045, c)); }

// Céu simples: gradiente, faixa clara no horizonte, serra ao longe e disco do sol. `blur` 0..1.
vec3 environment(vec3 d, float blur)
{
    float ridge = 0.045 + 0.030*sin(atan(d.x, d.z)*5.0) + 0.018*sin(atan(d.x, d.z)*13.0 + 1.7);
    float w = 0.012 + blur*0.9;
    vec3 sky = mix(skyHorizon, skyZenith, pow(clamp(d.y, 0.0, 1.0), 0.55));
    vec3 land = groundColor*mix(0.55, 1.0, smoothstep(0.0, -0.5, d.y));
    vec3 c = mix(land, sky, smoothstep(ridge - w, ridge + w, d.y));
    float s = max(dot(d, sunDirection), 0.0);
    return c + sunColor*(pow(s, mix(900.0, 6.0, sqrt(blur)))*mix(2.2, 0.05, sqrt(blur)) + pow(s, 24.0)*0.05*(1.0 - blur));
}

float shadow(vec3 p, vec3 n)
{
    vec4 q = shadowMatrix*vec4(p + n*0.006, 1.0);
    vec3 c = q.xyz/q.w*0.5 + 0.5;
    if (any(lessThan(c, vec3(0.0))) || any(greaterThan(c, vec3(1.0)))) return 1.0;
    float a = 6.2832*fract(52.9829189*fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    mat2 r = mat2(cos(a), sin(a), -sin(a), cos(a));
    float lit = 0.0;
    for (int i = 0; i < 16; i++)
    {
        float t = (float(i) + 0.5)/16.0;
        vec2 o = r*(sqrt(t)*vec2(cos(float(i)*2.39996), sin(float(i)*2.39996)));
        lit += step(c.z - 0.00004, texture(shadowMap, c.xy + o*shadowTexel*2.6).r);
    }
    return lit/16.0;
}

vec3 direct_light(Surface s, vec3 v, vec3 l, vec3 radiance)
{
    float nl = max(dot(s.normal, l), 0.0);
    if (nl <= 0.0) return vec3(0.0);
    vec3 h = normalize(v + l);
    float nv = max(dot(s.normal, v), 1e-3), nh = max(dot(s.normal, h), 0.0), vh = max(dot(v, h), 0.0);
    float a = max(s.roughness*s.roughness, 0.003), a2 = a*a;
    float d = a2/(PI*pow(nh*nh*(a2 - 1.0) + 1.0, 2.0));
    float k = a*0.5;
    float g = 0.25/((nv*(1.0 - k) + k)*(nl*(1.0 - k) + k));
    vec3 f0 = mix(vec3(0.04), s.albedo, s.metallic);
    vec3 f = f0 + (1.0 - f0)*pow(1.0 - vh, 5.0);
    return ((1.0 - f)*(1.0 - s.metallic)*s.albedo/PI + min(d*g, 60.0)*f)*radiance*nl;
}

vec3 shade(Surface s, vec3 world_pos)
{
    vec3 v = normalize(cameraPosition - world_pos);
    float nv = max(dot(s.normal, v), 1e-3);
    vec3 c = direct_light(s, v, sunDirection, sunColor*PI)*shadow(world_pos, s.normal);
    c += direct_light(s, v, rimDirection, rimColor*PI)*mix(0.35, 1.0, s.ao);

    // Ambiente: hemisfério para o difuso; reflexo do céu com a aproximação de Karis para o especular.
    vec3 sky = mix(skyHorizon, skyZenith, 0.45);
    vec3 ambient = mix(groundColor*0.55, sky, s.normal.y*0.5 + 0.5);
    vec3 f0 = mix(vec3(0.04), s.albedo, s.metallic);
    vec4 r = s.roughness*vec4(-1.0, -0.0275, -0.572, 0.022) + vec4(1.0, 0.0425, 1.04, -0.04);
    float a004 = min(r.x*r.x, exp2(-9.28*nv))*r.x + r.y;
    vec2 ab = vec2(-1.04, 1.04)*a004 + r.zw;
    vec3 spec = f0*ab.x + ab.y;
    float spec_ao = clamp(pow(nv + s.ao, exp2(-16.0*s.roughness - 1.0)) - 1.0 + s.ao, 0.0, 1.0);
    // Vinco claro não fica cinza-morto: parte da luz presa volta com a cor da superfície.
    vec3 ao = s.ao*mix(vec3(1.0), 1.0 + 0.35*s.albedo, 1.0 - s.ao);
    c += ambient*s.albedo*(1.0 - s.metallic)*ao;
    c += environment(reflect(-v, s.normal), s.roughness)*spec*spec_ao;
    return c + s.emissive;
}
