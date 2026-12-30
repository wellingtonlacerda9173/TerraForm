// O ar do planeta, comum ao céu e à névoa: o que some na distância some na cor exata do céu atrás dele.
// Quem inclui já incluiu frame.glsl.

uniform sampler2D skyMap;       // manchas que emendam: R cúmulo, G detalhe, B fios de poeira, A crateras

const float CLOUD_BASE = 640.0, CLOUD_DEPTH = 150.0;    // metros acima da planície

// Cor do ar na direção `d`, sem astros nem nuvens.
vec3 sky_color(vec3 d)
{
    float away = 1.0 - dot(d, uSkySun);         // 0 no sol, 2 do lado oposto
    float haze = exp(-max(d.y, 0.0)*uSkyHaze);
    float side = 1.0 - 0.5*away, near = 1.0/(1.0 + away*uSkyHaloWidth);
    side *= side;
    return mix(uSkyZenith, uSkyHorizon, haze) + uSkyGlow*(side*side*haze) + uSkyHalo*(near*near);
}

// Quanto de nuvem há sobre um ponto do mapa (metros): acima de zero é nuvem, e o valor é a espessura.
float cloud_shape(vec2 at, float lod)
{
    float big = textureLod(skyMap, at/2700.0, lod).r, small = textureLod(skyMap, at/730.0, lod + 1.9).g;
    return big + 0.30*(small - 0.5) - (1.0 - uSkyClouds);
}

// Parede de poeira entre o olho e o fim do raio: cor e quanto tapa. `d` unitário, `len` em metros.
vec4 storm_wall(vec3 d, float len)
{
    if (uStormDensity <= 0.0) return vec4(0.0);
    float pace = dot(d.xz, uStormDir), enter = 0.0, leave = len;
    if (uStormGap > 0.0)
    {
        if (pace > -1e-3) return vec4(0.0);
        enter = uStormGap/-pace;
    }
    else if (pace > 1e-3) leave = min(leave, -uStormGap/pace);
    if (enter >= leave) return vec4(0.0);

    // Rolos de poeira no ponto em que o raio entra. Quem já está dentro não os distingue.
    vec3 at = d*enter;
    vec2 face = vec2(dot(at.xz, vec2(-uStormDir.y, uStormDir.x)), at.y);
    float slow = uTime*0.004, far = smoothstep(20.0, 160.0, enter), lump = 0.5;
    if (far > 0.0)
        lump = textureLod(skyMap, face/2300.0 + vec2(slow*0.2, -slow*0.7), 0.0).b*0.45
               + textureLod(skyMap, face/900.0 + vec2(slow*0.6, -slow*2.0), 1.0).g*0.35
               + textureLod(skyMap, face/310.0 + vec2(slow*2.0, -slow*5.0), 1.0).g*0.20;
    float top = uStormTop*(0.62 + 0.62*mix(0.5, lump, far)) + uFogHeight - uCameraPos.y;
    if (d.y*enter > top) return vec4(0.0);
    if (d.y > 0.0) leave = min(leave, top/d.y);
    float hide = 1.0 - exp(-uStormDensity*(leave - enter));
    float edge = far > 0.0 ? smoothstep(0.0, 0.16*uStormTop*far + 1.0, top - d.y*enter) : 1.0;
    float light = mix(1.0 + 0.25*d.y + 0.30*(lump - 0.5), 0.50 + 0.55*lump + 0.35*clamp(at.y/uStormTop, 0.0, 1.0), far);
    // De longe, o ar no caminho clareia a parede, como faz com as montanhas.
    vec3 color = mix(uStormColor*light, sky_color(d), 0.60*(1.0 - exp(-enter/650.0)));
    return vec4(color, hide*edge);
}

// Sombra de nuvem, larga e suave: a mesma nuvem que se vê, projetada pela luz.
float cloud_shadow(vec3 world)
{
    if (uSkyClouds <= 0.0) return 1.0;
    float rise = uFogHeight + CLOUD_BASE - world.y;
    vec2 at = world.xz + uSunDir.xz*(rise/max(uSunDir.y, 0.25)) + uCloudDrift;
    return 1.0 - 0.62*smoothstep(-0.02, 0.22, cloud_shape(at, 3.0));
}
