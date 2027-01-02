#version 330
#include "lighting.glsl"
#include "terrain_water.glsl"
#include "growth.glsl"
// Solo. O que ele é (areia, neve, gelo...) e para onde aponta vêm de mapas do mundo inteiro, iguais em
// qualquer nível de malha: trocar de nível não muda cor nem luz.

in vec3 fragOffset;
in vec3 fragNormal;
in float fragOpen;
in vec2 fragMap;
in vec2 fragRegion;
uniform sampler2DArray albedoMap;
uniform sampler2DArray reliefMap;       // normal em x e y, rugosidade, altura
uniform sampler2D surfaceMap;           // normal em x e z, céu aberto, água
uniform sampler2D soilMapA;             // areia, rocha, neve, gelo
uniform sampler2D soilMapB;             // basalto, grama, barro, lava
uniform sampler2D floorMap;             // piso construído, por coluna
uniform sampler2D noiseMap;             // dois ruídos largos, um fino e a borda de placas
uniform vec4 uCopy;
uniform float uThaw;                    // 0 = planeta congelado, 1 = terraformado
uniform vec2 uWaterFade;                // onde a malha de água dá lugar à água deste material
out vec4 finalColor;

// Camadas dos dois atlas, na ordem de kLayers em src/terrain/materials.cpp.
const int REGOLITH = 0, SAND = 1, DIRT = 2, ROCK = 3, GRAVEL = 4, BASALT = 5, SNOW = 6, ICE = 7, GRASS = 8, MUD = 9;
const int CONCRETE = 10, PANEL_DARK = 11, PANEL_WHITE = 12;

const float kRepeat = 3.4;              // metros por repetição
const mat2 kTurn = mat2(0.788, 0.616, -0.616, 0.788);

const float kReliefEnd = 190.0;         // daqui em diante o relevo da textura é menor que o pixel

struct Material { vec3 albedo; vec2 tilt; float roughness; float height; };

vec2 uvEven, uvOdd;
float oddShare, relief;                 // relief: 1 perto, 0 onde o relevo já não é lido

// Os desvios deste shader pulam só leituras de peso zero na divisa: o nível de detalhe errado que a placa
// pode escolher no pixel vizinho não chega à imagem.

// Duas escalas do mesmo material, uma girada, misturadas em manchas: a repetição não aparece. Com a
// distância as escalas crescem, cada uma trocando de tamanho só quando não está à vista.
void place_material(vec2 p, float dist, float patchy)
{
    float octave = clamp(0.5*log2(max(dist, 0.1)/12.0), 0.0, 5.0);
    float even = 2.0*floor((octave + 1.0)*0.5), odd = 2.0*floor(octave*0.5) + 1.0;
    uvEven = p/(kRepeat*exp2(even));
    uvOdd = kTurn*p/(kRepeat*exp2(odd)) + 0.37;
    oddShare = 1.0 - abs(octave - odd);
    oddShare = max(oddShare, smoothstep(0.44, 0.58, patchy)*(1.0 - smoothstep(0.0, 1.0, octave)));
    relief = 1.0 - smoothstep(0.6*kReliefEnd, kReliefEnd, dist);
}

Material material(int layer)
{
    float k = smoothstep(0.08, 0.92, oddShare);
    vec3 c = vec3(0.0);
    vec4 r = vec4(0.0);
    vec2 tilt = vec2(0.0);
    if (k < 1.0)
    {
        c = texture(albedoMap, vec3(uvEven, layer)).rgb*(1.0 - k);
        if (relief > 0.0)
        {
            vec4 a = texture(reliefMap, vec3(uvEven, layer));
            r = a*(1.0 - k);
            tilt = (a.rg*2.0 - 1.0)*vec2(1.0, -1.0)*(1.0 - k);
        }
    }
    if (k > 0.0)
    {
        c += texture(albedoMap, vec3(uvOdd, layer)).rgb*k;
        if (relief > 0.0)
        {
            vec4 b = texture(reliefMap, vec3(uvOdd, layer));
            r += b*k;
            tilt += (b.rg*2.0 - 1.0)*vec2(1.0, -1.0)*kTurn*k;
        }
    }
    return Material(c, tilt*relief, mix(0.9, r.b, relief), mix(0.5, r.a, relief));
}

// Camadas de sedimento da encosta: faixas largas claras e escuras, com filetes, onduladas de leve.
// Devolve o tom (0 escuro, 1 claro) e quanto a faixa sobressai.
vec2 strata(vec2 p, float y, vec4 broad, vec4 grain)
{
    float at = y + 7.0*(broad.r - 0.5) + 1.3*(grain.g - 0.5);
    float wide = texture(noiseMap, vec2(at/61.0, 0.37)).r;
    float thin = texture(noiseMap, vec2(at/17.0, 0.11)).b;
    float next = texture(noiseMap, vec2((at + 0.35)/17.0, 0.11)).b;
    return vec2(smoothstep(0.22, 0.80, 0.55*wide + 0.45*thin), next - thin);
}

// Crosta que racha e escorre encosta abaixo. Devolve o calor: 0 crosta fria, 1 rocha derretida.
float lava_heat(vec2 p, vec2 downhill)
{
    vec2 flow = downhill*min(1.0, 0.55/max(length(downhill), 1e-3))*1.6 + vec2(0.05, 0.03);
    float heat = 0.0;
    // Duas fases que se revezam: o desenho desliza sem nunca esticar até rasgar.
    for (int i = 0; i < 2; i++)
    {
        float phase = fract(uTime*0.07 + 0.5*float(i));
        vec2 q = p - flow*(phase - 0.5)*9.0 + 13.7*float(i);
        float plate = texture(noiseMap, q/21.0).a, chip = texture(noiseMap, q/6.7 + 0.3).a, melt = texture(noiseMap, q/33.0).r;
        float h = max(1.0 - smoothstep(0.03, 0.20, plate), 0.55*(1.0 - smoothstep(0.02, 0.16, chip)));
        heat += max(h, smoothstep(0.62, 0.86, melt))*(1.0 - abs(2.0*phase - 1.0));
    }
    return heat;
}

// Os dois maiores pesos, e o terceiro: descontado, quando ele ultrapassa o segundo os dois valem zero.
int first = 0, second = 0;
float w1 = 0.0, w2 = 0.0, w3 = 0.0;

void rank(int layer, float w)
{
    bool top = w > w1, next = w > w2;
    w3 = next ? w2 : max(w3, w);
    second = top ? first : next ? layer : second;
    w2 = top ? w1 : next ? w : w2;
    first = top ? layer : first;
    w1 = top ? w : w1;
}

int floor_at(ivec2 q) { return int(texelFetch(floorMap, clamp(q, ivec2(0), textureSize(floorMap, 0) - 1), 0).r*255.0 + 0.5); }

void main()
{
    vec3 world = uCameraPos + fragOffset;
    float dist = length(fragOffset);
    if (air_clear(world) < 0.004) { finalColor = vec4(through_air(vec3(0.0), world), 1.0); return; }

    vec2 p = fragMap, size = vec2(textureSize(surfaceMap, 0));
    vec4 grain = texture(noiseMap, p/23.0), broad = texture(noiseMap, p/190.0 + 0.21);
    vec4 crumbs = dist < 150.0 ? texture(noiseMap, p/5.1 + 0.47) : vec4(0.5);
    // A fronteira entre solos segue o ruído, nunca a grade das colunas.
    vec2 stray = (grain.rg - 0.5)*3.4 + (crumbs.rg - 0.5)*1.1;
    vec4 surface = texture(surfaceMap, (p + 0.5)/size);
    vec4 a = texture(soilMapA, (p + stray + 0.5)/size), b = texture(soilMapB, (p + stray + 0.5)/size);

    vec2 lean = (surface.rg*255.0 - 128.0)/127.0;
    vec3 smooth_n = normalize(vec3(lean.x*uCopy.x, sqrt(max(1.0 - dot(lean, lean), 0.01)), lean.y*uCopy.y));
    vec3 mesh_n = unit(fragNormal, smooth_n);
    // Buraco e quina têm detalhe que o mapa de 1 m não guarda; ali, de perto, vale a normal da malha.
    float close = 1.0 - smoothstep(34.0, 60.0, dist);
    vec3 n = unit(mix(smooth_n, mesh_n, close*smoothstep(0.05, 0.22, length(mesh_n - smooth_n))), mesh_n);

    // ---- Quanto há de cada solo ----
    // A areia vem do mapa desfocado e avança em línguas de vários metros sobre o regolito.
    float drift = texture(soilMapA, (p + 0.5)/size, 3.0).r;
    drift = smoothstep(0.38, 0.62, drift + 0.9*(broad.r - 0.5) + 0.7*(grain.r - 0.5))*step(0.02, drift);
    a.r = min(mix(a.r, drift, 0.85), max(1.0 - a.g - a.b - a.a - dot(b, vec4(1.0)), 0.0));
    float bare = max(1.0 - dot(a, vec4(1.0)) - dot(b, vec4(1.0)), 0.0);
    // Vegetação: o tapete de perto são plantas de verdade; este verde é o chão entre elas e tudo o que está longe.
    // As contas são as de plants.cpp, com o mesmo ruído. `green` sobe devagar, em vários metros; quem faz a borda é
    // `turf`, em tufos, mais abaixo.
    float green = b.g;
    if (uGrowth + uPatches[0].z + uPatches[1].z + uPatches[2].z + uPatches[3].z > 0.0)
    {
        float moist = 0.6*broad.g + 0.4*grain.g + 0.42*b.b;
        float rich = bare + b.b + 0.25*a.r + 0.2*a.g + 0.12*b.r;
        float high = 1.0 - 0.94*smoothstep(14.0, 75.0, world.y - 92.0);
        float ripe = smoothstep(-0.06, 0.46, growth_at(p) - 0.62*(1.0 - moist));
        green += rich*high*smoothstep(0.74, 0.92, n.y)*ripe*mix(0.24, 1.0, smoothstep(0.24, 0.66, moist))*(1.0 - smoothstep(0.1, 0.6, surface.a));
        green = min(green, 1.0);
    }
    float cliff = smoothstep(0.845, 0.735, n.y + 0.10*(grain.b - 0.5));     // rocha à mostra acima de uns 38 graus
    // Terraformação: o regolito vira terra e barro em manchas que crescem com o degelo.
    float alive = bare*smoothstep(0.0, 0.3, uThaw*1.25 - 0.75*broad.g - 0.25*grain.r);
    float dry = bare - alive;
    float stony = smoothstep(0.50, 0.72, 0.62*broad.b + 0.38*grain.g), pale = smoothstep(0.60, 0.80, 0.7*broad.r + 0.3*grain.r);
    rank(REGOLITH, dry*(1.0 - 0.80*stony)*(1.0 - 0.85*pale));
    rank(GRAVEL, dry*0.80*stony*(1.0 - pale) + 0.25*a.g);
    rank(SAND, a.r + dry*0.85*pale);
    rank(DIRT, alive*0.55 + 0.25*b.g*(1.0 - uThaw));
    rank(MUD, b.b + alive*0.45);
    rank(ROCK, a.g*0.75);
    rank(SNOW, a.b*(1.0 - smoothstep(0.55, 1.1, uThaw + 0.4*grain.r)*0.45));
    rank(ICE, a.a);
    rank(BASALT, b.r + b.a);

    float frozen = a.a*(1.0 - b.a), wall = cliff*(1.0 - b.a)*(1.0 - 0.8*a.a);
    place_material(p, dist, crumbs.r*0.6 + grain.r*0.4);
    Material m = Material(vec3(0.0), vec2(0.0), 0.9, 0.5);
    float turf = 0.0;
    if (wall < 0.99)
    {
        // A relva entra em tufos, por cima do que houver; antes dela a terra escurece e puxa para o oliva.
        turf = green > 0.0 ? smoothstep(-0.30, 0.30, green - 0.10 - 0.80*(0.65*crumbs.r + 0.35*grain.b)) : 0.0;
        if (turf < 0.98)
        {
            m = material(first);
            float share = max(w2 - w3, 0.0)/max(w1 + w2 - 2.0*w3, 1e-4);
            if (share > 0.17)       // abaixo disso a mistura pela altura só passa de zero em pedra isolada
            {
                Material other = material(second);
                float k = smoothstep(0.32, 0.68, share + 1.7*(other.height - m.height)*share*(1.0 - share));
                m.albedo = mix(m.albedo, other.albedo, k);
                m.tilt = mix(m.tilt, other.tilt, k);
                m.roughness = mix(m.roughness, other.roughness, k);
                m.height = mix(m.height, other.height, k);
            }
            float humus = smoothstep(0.0, 0.55, green);
            m.albedo = mix(m.albedo, vec3(dot(m.albedo, vec3(0.50)))*vec3(1.12, 0.96, 0.54), 0.60*humus);
            m.roughness = mix(m.roughness, 1.0, 0.7*humus);
        }
        if (turf > 0.02)
        {
            Material grass = material(GRASS);
            turf = turf >= 0.98 ? 1.0 : smoothstep(0.12, 0.88, turf + 1.5*(grass.height - m.height)*turf*(1.0 - turf));
            // Do verde fechado das baixadas ao palha das manchas secas.
            grass.albedo *= mix(vec3(1.10, 0.96, 0.80), vec3(0.80, 0.86, 0.78), smoothstep(0.30, 0.70, 0.6*broad.g + 0.4*grain.g));
            m.albedo = mix(m.albedo, grass.albedo, turf);
            m.tilt = mix(m.tilt, grass.tilt, turf);
            m.roughness = mix(m.roughness, 1.0, turf);      // folhagem não reflete o sol como areia molhada
            m.height = mix(m.height, grass.height, turf);
        }
        else turf = 0.0;
    }
    vec3 bent = normalize(vec3(n.x + m.tilt.x*n.y, n.y, n.z + m.tilt.y*n.y));

    // ---- Encosta: rocha em camadas, projetada de lado ----
    if (wall > 0.01)
    {
        vec2 side = pow(abs(n.xz), vec2(4.0));
        side = smoothstep(0.12, 0.88, side/(side.x + side.y));
        side /= side.x + side.y;
        vec2 px = vec2(world.z, -world.y)/5.2, pz = vec2(world.x, -world.y)/5.2;
        vec4 rx = vec4(0.5, 0.5, 0.9, 0.5), rz = rx;
        vec3 rock = vec3(0.0);
        if (side.x > 0.0)
        {
            rock = texture(albedoMap, vec3(px, ROCK)).rgb*side.x;
            if (relief > 0.0) rx = mix(rx, texture(reliefMap, vec3(px, ROCK)), relief);
        }
        if (side.y > 0.0)
        {
            rock += texture(albedoMap, vec3(pz, ROCK)).rgb*side.y;
            if (relief > 0.0) rz = mix(rz, texture(reliefMap, vec3(pz, ROCK)), relief);
        }
        float rough = rx.b*side.x + rz.b*side.y, high = rx.a*side.x + rz.a*side.y;
        vec2 layer = strata(p, world.y, broad, grain);
        vec3 tone = mix(vec3(0.62, 0.52, 0.48), vec3(1.75, 1.95, 2.05), layer.x);
        rock = 1.45*mix(rock, vec3(dot(rock, vec3(0.33)))*vec3(1.20, 1.00, 0.84), 0.30 + 0.45*layer.x)*tone;
        rock = mix(rock, vec3(dot(rock, vec3(0.33)))*vec3(0.42, 0.38, 0.36), b.r);
        rock = mix(rock, rock*vec3(0.86, 0.95, 1.05), a.b);
        vec3 rock_n = n;
        vec2 tx = (rx.rg*2.0 - 1.0)*side.x, tz = (rz.rg*2.0 - 1.0)*side.y;
        rock_n += vec3(tz.x, tx.y + tz.y, tx.x)*0.9 + vec3(0.0, 2.6*layer.y, 0.0);
        // Neve e areia ficam nos degraus da rocha.
        float hold = smoothstep(0.30, 0.70, wall + 0.55*(high - m.height)*(1.0 - abs(2.0*wall - 1.0)));
        m.albedo = mix(m.albedo, rock, hold);
        m.roughness = mix(m.roughness, rough, hold);
        m.height = mix(m.height, high, hold);
        bent = unit(mix(bent, unit(rock_n, n), hold), n);
    }

    // ---- Tom ----
    // Variação em dezenas e em centenas de metros, para o campo aberto não ser uma cor só.
    float tone = mix(0.52, 1.18, smoothstep(0.15, 0.85, 0.55*broad.g + 0.45*fragRegion.r))*mix(0.88, 1.10, grain.g);
    vec3 warm = mix(vec3(0.74, 0.55, 0.46), vec3(0.68, 0.64, 0.62), fragRegion.g*0.65 + broad.b*0.35);
    warm *= mix(vec3(1.0), vec3(1.22, 1.30, 1.42), a.r);     // areia clara
    float mineral = 1.0 - max(max(a.b, a.a), 0.85*turf);     // neve, gelo e grama não têm cor de poeira
    m.albedo *= mix(vec3(1.0), tone*warm, mineral);

    Surface s;
    s.albedo = m.albedo;
    s.roughness = clamp(m.roughness, 0.12, 1.0);
    s.metallic = 0.0;
    s.normal = bent;
    s.ao = surface.b*mix(1.0, fragOpen, close)*mix(1.0, 0.62 + 0.38*smoothstep(0.05, 0.55, m.height), 1.0 - 0.6*smoothstep(20.0, 120.0, dist));
    s.emissive = vec3(0.0);

    // ---- Gelo: rachaduras em duas profundidades e a cor de dentro ----
    if (frozen > 0.05)
    {
        vec3 v = -fragOffset/dist;
        vec2 inward = v.xz/max(v.y, 0.30);
        float shallow = texture(noiseMap, p/17.0).a, deep = texture(noiseMap, (p - inward*0.7)/29.0 + 0.4).a;
        float crack = max(0.55*(1.0 - smoothstep(0.0, 0.035, shallow)), 0.30*(1.0 - smoothstep(0.0, 0.06, deep)));
        float frost = smoothstep(0.52, 0.75, 0.6*broad.r + 0.4*grain.b);
        vec3 inside = mix(vec3(0.035, 0.120, 0.170), vec3(0.17, 0.34, 0.42), smoothstep(0.2, 0.8, texture(noiseMap, (p - inward*1.4)/11.0).r));
        vec3 ice = mix(inside, s.albedo, 0.30 + 0.45*frost) + crack*vec3(0.42, 0.52, 0.56);
        s.albedo = mix(s.albedo, ice, frozen);
        s.roughness = mix(s.roughness, mix(0.16, 0.65, frost), frozen);
        s.normal = normalize(mix(s.normal, n, 0.6*frozen*(1.0 - frost)));
        // Luz que entra e volta espalhada.
        s.emissive += frozen*inside*0.10*(uSkyAmbient + uSunColor*max(uSunDir.y, 0.0)*0.5);
    }

    // ---- Lava ----
    if (b.a > 0.02)
    {
        float melted = smoothstep(0.30, 0.62, b.a + 0.35*(grain.b - 0.5));
        float heat = lava_heat(p, smooth_n.xz)*melted;
        vec3 glow = from_display(vec3(0.62, 0.10, 0.02))*smoothstep(0.0, 0.35, heat) +
                    from_display(vec3(1.0, 0.50, 0.12))*3.6*smoothstep(0.25, 1.0, heat);
        s.albedo = mix(s.albedo, vec3(0.030, 0.026, 0.024), melted);
        s.emissive += (glow + melted*from_display(vec3(0.30, 0.05, 0.02)))/uExposure;
        s.roughness = mix(s.roughness, 0.75, melted);
    }

    // ---- Piso construído: reto na coluna, de propósito; só o da base, redonda, tem a borda aparada ----
    int kind = floor_at(ivec2(floor(p + 0.5)));
    if (kind == 3)
    {
        ivec2 q = ivec2(floor(p));
        vec2 f = p - vec2(q);
        vec4 inside = vec4(floor_at(q) == 3, floor_at(q + ivec2(1, 0)) == 3, floor_at(q + ivec2(0, 1)) == 3, floor_at(q + 1) == 3);
        if (mix(mix(inside.x, inside.y, f.x), mix(inside.z, inside.w, f.x), f.y) < 0.62 || mesh_n.y < 0.97) kind = 0;
    }
    if (kind == 1 || kind == 2 || kind == 3)
    {
        int layer = kind == 1 ? CONCRETE : kind == 2 ? PANEL_DARK : PANEL_WHITE;
        vec2 uv = (p + 0.5)/(kind == 3 ? 2.0 : 4.0);
        vec4 r = texture(reliefMap, vec3(uv, layer));
        vec3 c = texture(albedoMap, vec3(uv, layer)).rgb;
        // Poeira trazida pelo vento, só do lado de fora.
        float dust = kind == 3 ? 0.0 : 0.65*smoothstep(0.38, 0.80, 0.5*grain.r + 0.3*crumbs.g + 0.2*(1.0 - r.a));
        s.albedo = mix(c, s.albedo, dust);
        s.roughness = mix(r.b, 0.9, dust);
        s.normal = normalize(vec3((r.r*2.0 - 1.0)*(1.0 - dust), 1.0, (1.0 - r.g*2.0)*(1.0 - dust)));
        s.ao = 1.0;
        s.emissive = vec3(0.0);
    }

    // Chuva: a água enche os poros, escurece o solo e o deixa liso. Pedra e gelo mudam pouco.
    if (uWet > 0.0)
    {
        float soaked = uWet*(1.0 - frozen)*smoothstep(0.30, 0.85, s.normal.y);
        s.albedo *= mix(1.0, 0.52, soaked);
        s.roughness = mix(s.roughness, 0.24 + 0.30*m.height, soaked);
        s.normal = normalize(mix(s.normal, n, 0.55*soaked));
    }

    vec3 c = shade(s, world);
    // Longe não há malha de água: o relevo leva a superfície do lago.
    float wet = smoothstep(0.35, 0.65, surface.a + 0.2*(crumbs.b - 0.5))*smoothstep(uWaterFade.x, uWaterFade.y, dist);
    if (wet > 0.0)
    {
        vec4 water = water_surface(world, p, 2.5*wet, dist);
        c = mix(c, water.rgb, water.a*wet);
    }
    finalColor = vec4(c, 1.0);
}
