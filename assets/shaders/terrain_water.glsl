// Superfície de água, comum à malha de água (perto) e ao relevo distante, que a leva no próprio material.
// Pedido do dono: reflexo suave e contínuo, sem manchas claras piscando. Por isso o reflexo é o céu do
// quadro (sem imagem da cena) e o brilho do sol é largo, com teto.

uniform sampler2D waveMap;      // inclinação da onda em x e z, e altura

// Cor e opacidade. `p` em metros no mapa, `depth` = coluna de água sobre o leito, em metros.
vec4 water_surface(vec3 world, vec2 p, float depth, float dist)
{
    vec3 v = normalize(uCameraPos - world);
    vec3 w0 = texture(waveMap, p/7.3 + uTime*vec2(0.018, 0.011)).rgb - 0.5;
    vec3 w1 = texture(waveMap, vec2(p.y, -p.x)/3.1 + uTime*vec2(-0.021, 0.027)).rgb - 0.5;
    float calm = 1.0/(1.0 + dist*0.035);        // de longe as ondas são menores que o pixel
    vec2 slope = (w0.xy*0.30 + w1.xy*0.22)*calm*smoothstep(0.0, 0.5, depth);
    vec3 n = normalize(vec3(-slope.x, 1.0, -slope.y));

    float nv = clamp(dot(n, v), 0.02, 1.0);
    float mirror = 0.02 + 0.98*pow(1.0 - nv, 5.0);
    vec3 r = reflect(-v, n);
    vec3 sky = sky_color(vec3(r.x, max(r.y, 0.0), r.z));
    // Céu de areia espelhado inteiro faria o lago parecer areia: a água puxa o reflexo para o azul.
    sky = mix(sky, dot(sky, vec3(0.30, 0.59, 0.11))*vec3(0.42, 0.62, 0.78), 0.70);

    float sun = max(uSunDir.y, 0.0), lit = sun > 0.0 ? sun_shadow(world, vec3(0.0, 1.0, 0.0))*cloud_shadow(world) : 0.0;
    vec3 light = uSkyAmbient + uSunColor*sun*lit;
    // Raso é verde-azulado e deixa ver o leito; fundo escurece.
    vec3 body = mix(vec3(0.050, 0.120, 0.115), vec3(0.012, 0.050, 0.072), smoothstep(0.4, 3.2, depth))*light;
    float clear = exp(-0.62*max(depth, 0.0)/max(nv, 0.45));
    float cover = 1.0 - clear*(1.0 - mirror);
    vec3 c = (mirror*sky + (1.0 - mirror)*(1.0 - clear)*body)/max(cover, 1e-3);

    vec3 h = normalize(v + uSunDir);
    float spark = pow(max(dot(n, h), 0.0), 180.0);
    c += uSunColor*lit*min(spark*1.4, 0.9)/max(cover, 0.25);

    // Espuma leve na margem, que avança e recua devagar: 716 vezes por volta do relógio.
    float edge = depth + 0.05*sin(uTime*0.8997521 + 9.0*w0.z) + 0.16*w1.z;
    float foam = (1.0 - smoothstep(0.02, 0.13, edge))*0.42*calm;
    c = mix(c, light*0.55, foam);
    cover = max(cover, foam)*smoothstep(0.0, 0.035, depth);
    return vec4(through_air(c, world), cover);
}
