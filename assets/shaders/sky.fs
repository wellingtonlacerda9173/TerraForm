#version 330
#include "frame.glsl"
#include "color.glsl"
#include "sky.glsl"
// O céu inteiro: ar, sol, luas, planeta, estrelas e nuvens. Os astros ficam ATRÁS do ar: a luz deles é somada
// à do ar e some perto do horizonte, como a de tudo que está longe.

in vec3 ray;
out vec4 finalColor;

uniform vec4 uSunDisc;          // cor e raio
uniform vec4 uMoon[2];          // direção e raio
uniform vec4 uPlanet;
uniform vec3 uPlanetAxis;
uniform vec4 uStars;            // brilho, parte das células com estrela, Via Láctea, brilho da estrela cadente
uniform vec2 uStarTurn;
uniform vec3 uMeteorHead, uMeteorTail;
uniform float uVeil, uOvercast;

uint hash(uint h)
{
    h = (h ^ h >> 15u)*2654435769u;
    return h ^ h >> 13u;
}

// ---- Estrelas ----

// Uma por célula de um cubo em volta do olho, longe da borda da célula: nunca é preciso olhar a vizinha.
vec3 star_layer(vec3 d, float pixel, float cells, float share, float gain, uint seed)
{
    vec3 a = abs(d);
    int axis = a.x >= a.y && a.x >= a.z ? 0 : a.y >= a.z ? 1 : 2;
    float major = d[axis];
    vec2 at = (vec2(d[(axis + 1)%3], d[(axis + 2)%3])/abs(major)*0.5 + 0.5)*cells;
    vec2 cell = floor(at);
    uint h = hash(uint(cell.x) + 128u*uint(cell.y) + 16384u*(uint(axis*2 + int(major > 0.0)) + seed) + 1u);
    if (float(h & 0xFFFFu)/65535.0 > share) return vec3(0.0);       // a maioria das células para aqui
    uint h1 = hash(h), h2 = hash(h1 + 1u);
    vec3 r = vec3(0.0, h1 & 0xFFFFu, h2 & 0xFFFFu)/65535.0, q = vec3(h1 >> 16u, h2 >> 16u, h >> 16u)/65535.0;

    vec2 place = ((cell + 0.15 + 0.7*q.xy)/cells*2.0 - 1.0);
    vec3 star;
    star[axis] = sign(major);
    star[(axis + 1)%3] = place.x;
    star[(axis + 2)%3] = place.y;
    // Nunca menor que um pixel: com o céu girando, a estrela piscaria ao passar entre dois.
    float size = max(0.62*pixel, 0.00050), far = length(d - normalize(star))/size;
    if (far > 3.0) return vec3(0.0);
    float light = 0.10 + 2.6*pow(r.y, 6.0);
    float twinkle = 1.0 - 0.30*(1.0 - 0.6*d.y)*(0.5 + 0.5*sin(uTime*(2.0 + 5.0*q.z) + 40.0*r.z));
    vec3 tint = mix(vec3(1.0, 0.72, 0.48), vec3(0.62, 0.78, 1.0), smoothstep(0.1, 0.9, r.z));
    return tint*(gain*light*twinkle*exp(-far*far)*(0.00050*0.00050)/(size*size)*2.2);
}

vec3 stars(vec3 d, float pixel)
{
    // O céu gira em torno de um polo inclinado.
    const vec3 POLE = vec3(0.0, 0.5547, -0.83205);
    vec3 s = d*uStarTurn.x + cross(POLE, d)*uStarTurn.y + POLE*dot(POLE, d)*(1.0 - uStarTurn.x);
    vec3 c = star_layer(s, pixel, 74.0, uStars.y, 0.85, 0u) + star_layer(s, pixel, 21.0, uStars.y*1.4, 2.6, 64u);

    // Via Láctea: faixa irregular, com um rasgo escuro no meio.
    const vec3 GALAXY = vec3(0.6428, 0.6428, 0.4167);
    float lat = dot(s, GALAXY);
    if (uStars.z > 0.0 && abs(lat) < 0.5)
    {
        vec2 at = vec2(dot(s, normalize(cross(GALAXY, POLE))), dot(s, normalize(cross(GALAXY, cross(GALAXY, POLE)))));
        float cloud = textureLod(skyMap, at*0.55 + lat*0.9, 1.0).b, dust = textureLod(skyMap, at*1.1 + vec2(0.3, lat*1.7), 1.5).b;
        float core = 0.45 + 0.55*smoothstep(-0.6, 1.0, at.x);
        float band = exp(-lat*lat*26.0)*(0.25 + 1.1*cloud) - 0.9*exp(-pow(lat*9.0 + 0.9*(dust - 0.5), 2.0))*smoothstep(0.35, 0.75, dust);
        c += mix(vec3(0.056, 0.066, 0.104), vec3(0.118, 0.100, 0.086), core*cloud)*(max(band, 0.0)*core*uStars.z);
    }
    return c;
}

vec3 meteor(vec3 d, float pixel)
{
    vec3 trail = uMeteorTail - uMeteorHead, p = d - uMeteorHead;
    float along = clamp(dot(p, trail)/dot(trail, trail), 0.0, 1.0);
    float width = max(0.9*pixel, 0.0008), far = length(p - trail*along)/width;
    return vec3(0.85, 0.93, 1.0)*exp(-far*far)*(1.0 - along)*(1.0 - along)*2.4;
}

// ---- Corpos ----

// Eixos da tela no lugar do astro: `d` em raios do corpo, a partir do centro.
vec2 on_disc(vec3 d, vec4 body, out vec3 right, out vec3 up)
{
    right = normalize(cross(vec3(0.0, 1.0, 0.0), body.xyz));
    up = cross(body.xyz, right);
    return vec2(dot(d, right), dot(d, up))/body.w;
}

// Pedra pequena e torta, cheia de crateras. Devolve luz e cobertura.
vec4 moon(vec3 d, vec4 body, float pixel, float seed)
{
    if (dot(d, body.xyz) < 1.0 - body.w*body.w) return vec4(0.0);
    vec3 right, up;
    vec2 p = on_disc(d, body, right, up);
    float turn = atan(p.y, p.x) + seed;
    p /= 1.0 + 0.085*sin(2.0*turn) + 0.045*sin(3.0*turn + 1.3) + 0.022*sin(7.0*turn + 0.4);
    float r = length(p), cover = 1.0 - smoothstep(1.0 - 1.6*pixel/body.w, 1.0, r);
    if (cover <= 0.0) return vec4(0.0);

    vec3 n = vec3(p, sqrt(max(1.0 - r*r, 0.0)));
    vec2 at = n.xy/(1.0 + n.z)*0.23 + seed*0.37;
    const float STEP = 0.006;
    float here = textureLod(skyMap, at, 1.0).a;
    vec2 slope = vec2(textureLod(skyMap, at + vec2(STEP, 0.0), 1.0).a, textureLod(skyMap, at + vec2(0.0, STEP), 1.0).a) - here;
    n = normalize(n - vec3(slope*3.2, 0.0));
    vec3 world_n = right*n.x + up*n.y - body.xyz*n.z;
    float lit = max(dot(world_n, uSkySun), 0.0);
    float stain = 0.55 + 0.45*textureLod(skyMap, at*0.6 + 0.4, 2.0).b;
    return vec4(vec3(1.0, 0.92, 0.84)*(1.5*stain*(0.5 + 0.7*here)*(sqrt(lit) + 0.012)), cover);
}

// Faixas do anel, do lado de dentro (0) ao de fora (1).
float ring_density(float at)
{
    float bands = 0.62 + 0.22*sin(at*21.0) + 0.16*sin(at*47.0 + 1.0);
    float gap = 1.0 - 0.85*exp(-pow((at - 0.66)*26.0, 2.0));
    return bands*gap*smoothstep(0.0, 0.14, at)*(1.0 - smoothstep(0.93, 1.0, at));
}

// Gigante gasoso de fundo: faixas suaves, lado escuro e anel fino que faz e recebe sombra.
vec4 planet(vec3 d, float pixel)
{
    const float INNER = 1.42, OUTER = 2.25;
    if (dot(d, uPlanet.xyz) < 1.0 - 0.5*OUTER*OUTER*uPlanet.w*uPlanet.w*1.05) return vec4(0.0);
    vec3 right, up;
    vec2 p = on_disc(d, uPlanet, right, up);
    // Base do corpo: x e y na tela, z para o olho.
    vec3 sun = vec3(dot(uSkySun, right), dot(uSkySun, up), -dot(uSkySun, uPlanet.xyz));
    vec3 axis = vec3(dot(uPlanetAxis, right), dot(uPlanetAxis, up), -dot(uPlanetAxis, uPlanet.xyz));
    float soft = 1.5*pixel/uPlanet.w, r2 = dot(p, p);
    vec3 c = vec3(0.0);
    float cover = 0.0, front = -1e3;

    if (r2 < 1.0)
    {
        vec3 n = vec3(p, sqrt(1.0 - r2));
        front = n.z;
        float lat = dot(n, axis);
        vec2 around = vec2(dot(n, normalize(cross(axis, vec3(0.0, 0.0, 1.0)))), lat);
        float swirl = textureLod(skyMap, around*vec2(0.10, 0.42) + 0.13, 2.5).b - 0.5;
        float band = 0.5 + 0.32*sin(lat*11.0 + 1.6*swirl) + 0.18*sin(lat*27.0 + 2.2*swirl + 0.8);
        vec3 tone = mix(vec3(0.34, 0.45, 0.49), vec3(0.74, 0.70, 0.60), clamp(band, 0.0, 1.0));
        tone = mix(tone, vec3(0.36, 0.42, 0.50), smoothstep(0.55, 0.95, abs(lat)));
        float day = dot(n, sun);
        // Sombra do anel, uma linha fina atravessando as faixas.
        float t = -lat/(abs(dot(axis, sun)) > 1e-3 ? dot(axis, sun) : 1e-3);
        float ringed = (length(n + sun*t) - INNER)/(OUTER - INNER);
        float shade = t > 0.0 && ringed > 0.0 && ringed < 1.0 ? 1.0 - 0.6*ring_density(ringed) : 1.0;
        c = tone*(smoothstep(-0.10, 0.75, day)*shade*mix(0.55, 1.0, n.z));
        // Fio de ar iluminado na borda do dia.
        c += vec3(0.42, 0.58, 0.62)*(pow(1.0 - n.z, 4.0)*smoothstep(-0.15, 0.4, day)*0.5);
        cover = 1.0 - smoothstep(1.0 - soft, 1.0, sqrt(r2));
        c *= cover;
    }

    float z = -(axis.x*p.x + axis.y*p.y)/axis.z;
    vec3 q = vec3(p, z);
    float at = (length(q) - INNER)/(OUTER - INNER);
    if (at > 0.0 && at < 1.0 && z > front)
    {
        float grain = ring_density(at)*0.62;
        float along = dot(q, sun);
        float dark = along < 0.0 ? 1.0 - smoothstep(0.86, 1.12, length(q - sun*along)) : 0.0;
        vec3 ice = vec3(0.70, 0.66, 0.58)*(0.75*(1.0 - 0.93*dark)*smoothstep(0.0, 0.12, abs(dot(axis, sun)) + 0.05));
        c = mix(c, ice, grain);
        cover = max(cover, grain);
    }
    return vec4(c, cover);
}

// ---- Nuvens ----

// Cúmulos: fatias finas de uma camada, mais estreitas para cima, iluminadas pelo lado do sol. Devolve luz e quanto
// deixa passar.
vec4 clouds(vec3 d, float pixel, vec3 air_color)
{
    const int SLICES = 6;
    float base = uFogHeight + CLOUD_BASE - uCameraPos.y, seen = smoothstep(0.015, 0.10, d.y);
    if (uSkyClouds <= 0.0 || seen <= 0.0 || base < 40.0) return vec4(0.0, 0.0, 0.0, 1.0);
    float reach = base/d.y, lod = max(log2(reach*pixel/d.y*512.0/2700.0)*0.75, 0.0);
    float depth = CLOUD_DEPTH*min(1.0, d.y*2.0);        // rente ao horizonte as fatias se separariam
    float shift = fract(52.9829189*fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    // Céu aberto sai logo: o detalhe não soma mais que 0,15.
    vec2 middle = uCameraPos.xz + d.xz*((base + 0.4*depth)/d.y) + uCloudDrift;
    float whole = textureLod(skyMap, middle/2700.0, lod).r - (1.0 - uSkyClouds);     // a mancha grande serve a todas
    if (whole < -0.16) return vec4(0.0, 0.0, 0.0, 1.0);
    // Quanta nuvem há do lado do sol: uma leitura serve a todas as fatias.
    float toward = cloud_shape(middle + uSunDir.xz*150.0, lod + 1.0);
    vec3 above = uSkyZenith*0.9 + uSkyHorizon*0.55, below = uSkyHorizon*0.50 + uGroundAmbient*0.5;
    float ahead = max(dot(d, uSunDir), 0.0);
    vec3 beam = uSunColor*(0.40 + 0.55*pow(ahead, 10.0));
    vec3 sum = vec3(0.0);
    float clear = 1.0;
    for (int i = 0; i < SLICES && clear > 0.03; i++)
    {
        float t = (float(i) + shift)/float(SLICES);
        vec2 at = uCameraPos.xz + d.xz*((base + t*depth)/d.y) + uCloudDrift;
        float body = whole + 0.30*(textureLod(skyMap, at/730.0, lod + 1.9).g - 0.5) - 0.42*t*t;
        if (body <= 0.0) continue;
        float shade = max(toward - 0.42*(t + 0.25)*(t + 0.25), 0.0);
        float a = smoothstep(0.0, 0.30, body)*0.68;
        vec3 lit = beam*exp(-5.0*shade - 0.8*(1.0 - t)) + mix(below, above, t);
        sum += lit*(clear*a);
        clear *= 1.0 - a;
    }
    // Longe, a nuvem também some no ar.
    float air = exp(-reach*0.00016)*seen;
    sum = mix(air_color*(1.0 - clear), sum, air);
    return vec4(sum*seen, 1.0 - (1.0 - clear)*seen);
}

void main()
{
    vec3 d = normalize(ray);
    float pixel = 2.0*uLens.y/uResolution.y;
    vec3 air = sky_color(d);
    // O que chega de fora do ar: quase nada rente ao horizonte.
    float clear = smoothstep(-0.004, 0.012, d.y)*exp(-0.34*uSkyHaze*exp(-max(d.y, 0.0)*7.0))*(1.0 - uOvercast);

    vec3 space = vec3(0.0);
    if (clear > 0.0)
    {
        if (uStars.x > 0.0) space = stars(d, pixel)*uStars.x;
        if (uStars.w > 0.0) space += meteor(d, pixel)*uStars.w;
        vec4 body = planet(d, pixel);
        space = space*(1.0 - body.a) + body.rgb;
        for (int i = 0; i < 2; i++)
        {
            body = moon(d, uMoon[i], pixel, 1.7 + 2.9*float(i));
            space = mix(space, body.rgb, body.a);
        }
        float r = length(d - uSkySun)/uSunDisc.a;
        if (r < 1.0) space = uSunDisc.rgb*(0.55 + 0.45*sqrt(1.0 - r*r))*(1.0 - smoothstep(1.0 - 1.5*pixel/uSunDisc.a, 1.0, r));
    }
    vec3 c = air + space*clear;

    // Véu de poeira: fios largos e altos, esticados pelo vento.
    if (uVeil > 0.0 && d.y > 0.0)
    {
        vec2 at = d.xz/(d.y + 0.16) + uCloudDrift*0.00006;
        float thin = textureLod(skyMap, at*vec2(0.085, 0.21), 1.0).b*0.65 + textureLod(skyMap, at*vec2(0.21, 0.47) + 0.3, 1.5).b*0.35;
        c *= 1.0 + 0.34*uVeil*(thin - 0.5)*smoothstep(0.0, 0.25, d.y);
    }
    vec4 cover = clouds(d, pixel, air);
    c = c*cover.a + cover.rgb;
    vec4 dust = storm_wall(d, 1e5);
    finalColor = vec4(mix(c, dust.rgb, dust.a), 1.0);
}
