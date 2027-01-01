#version 330
#include "lighting.glsl"
// Afloramento: rocha com o minério em veios e bolsões. De longe quem distingue é a cor do conjunto.

in vec3 fragOffset;
in vec4 fragNormal;
flat in int fragOre;
in vec3 fragAmount;             // minério, ponta de cristal, altura sobre o solo
uniform sampler2DArray albedoMap;
uniform sampler2DArray reliefMap;
uniform sampler2D noiseMap;
out vec4 finalColor;

const int ROCK = 3, BASALT = 5;
const int COAL = 1, IRON = 2, COPPER = 3, CRYSTAL = 4, METAL = 5;

void main()
{
    vec3 world = uCameraPos + fragOffset, v = -normalize(fragOffset);
    vec3 n = normalize(fragNormal.xyz);
    vec3 side = pow(abs(n), vec3(4.0));
    side /= side.x + side.y + side.z;
    vec2 px = vec2(world.z, -world.y), py = world.xz, pz = vec2(world.x, -world.y);
    int base = fragOre == COAL ? BASALT : ROCK;

    vec3 c = vec3(0.0);
    vec4 r = vec4(0.0), grain = vec4(0.0);
    vec3 bend = vec3(0.0);
    for (int i = 0; i < 3; i++)
    {
        vec2 uv = i == 0 ? px : i == 1 ? py : pz;
        float w = side[i];
        if (w < 0.02) continue;
        vec4 t = texture(reliefMap, vec3(uv/2.3, base));
        vec2 k = (t.rg*2.0 - 1.0)*w;
        bend += i == 0 ? vec3(0.0, k.y, k.x) : i == 1 ? vec3(k.x, 0.0, -k.y) : vec3(k.x, k.y, 0.0);
        c += w*texture(albedoMap, vec3(uv/2.3, base)).rgb;
        r += w*t;
        grain += w*texture(noiseMap, uv/3.7);
    }
    vec4 patches = texture(noiseMap, py/11.0 + 0.3);

    Surface s;
    s.normal = normalize(n + bend*0.9);
    s.metallic = 0.0;
    s.emissive = vec3(0.0);
    s.ao = fragNormal.w*(0.55 + 0.45*smoothstep(0.1, 0.6, r.a));
    s.roughness = r.b;

    // Veio nas divisas de placas do ruído, bolsão onde ele é alto. `far`: de longe o veio é menor que o
    // pixel, e a mancha média conserva a cor.
    float far = smoothstep(25.0, 90.0, length(fragOffset));
    float vein = 1.0 - smoothstep(0.05, 0.17, grain.a), pocket = smoothstep(0.50, 0.68, grain.r + 0.25*(patches.g - 0.5));
    float rich = fragAmount.x*mix(max(vein, pocket), 0.20 + 0.60*smoothstep(0.35, 0.65, patches.r), 0.7*far);

    if (fragOre == COAL)
    {
        c *= 0.55;
        c = mix(c, vec3(0.012, 0.012, 0.014), clamp(rich*1.5, 0.0, 1.0));
        s.roughness = mix(s.roughness, 0.52 + 0.3*grain.b, rich);
    }
    else if (fragOre == IRON)
    {
        c = mix(c, c*vec3(0.95, 0.68, 0.57), 0.8*fragAmount.x);
        c = mix(c, mix(vec3(0.120, 0.040, 0.021), vec3(0.290, 0.112, 0.045), grain.b), rich);
        s.roughness = mix(s.roughness, 0.85, rich);
    }
    else if (fragOre == COPPER)
    {
        c = mix(c, c*vec3(0.85, 1.0, 0.92), fragAmount.x);
        c = mix(c, mix(vec3(0.045, 0.230, 0.185), vec3(0.110, 0.400, 0.300), grain.b), rich);
        // Cobre vivo no meio do veio esverdeado.
        float bright = rich*(1.0 - smoothstep(0.02, 0.05, grain.a))*(1.0 - far);
        c = mix(c, vec3(0.72, 0.28, 0.12), bright);
        s.metallic = 0.9*bright;
        s.roughness = mix(mix(s.roughness, 0.7, rich), 0.35, bright);
    }
    else if (fragOre == CRYSTAL)
    {
        c = mix(c, c*vec3(0.72, 0.80, 1.05), fragAmount.x);
        c = mix(c, vec3(0.10, 0.30, 0.46), rich*0.8);
        s.roughness = mix(s.roughness, 0.25, rich);
        s.emissive += rich*vec3(0.010, 0.045, 0.075)/uExposure;
    }
    else if (fragOre == METAL)
    {
        c = mix(c, c*vec3(0.75, 0.80, 0.88), fragAmount.x);
        c = mix(c, vec3(0.56, 0.58, 0.62), rich);
        s.metallic = rich;
        s.roughness = mix(s.roughness, 0.30 + 0.25*grain.b, rich);
    }

    if (fragAmount.y > 0.5)     // ponta de cristal: vidro colorido, claro onde é fino e na aresta
    {
        float up = fragAmount.z, rim = pow(1.0 - clamp(dot(n, v), 0.0, 1.0), 2.5);
        vec3 deep = mix(vec3(0.030, 0.130, 0.260), vec3(0.200, 0.520, 0.640), up);
        c = deep*(0.75 + 0.5*grain.r);
        s.normal = normalize(n + bend*0.12);
        s.roughness = 0.10;
        s.ao = mix(0.6, 1.0, up);
        // Luz que atravessa, e um brilho próprio fraco que se vê no escuro.
        s.emissive = deep*(0.35*(uSkyAmbient + uSunColor*max(uSunDir.y, 0.0)*0.6) + (0.10 + 0.30*rim + 0.12*up)/uExposure);
    }
    else
    {
        // Poeira nos topos e junto do chão: a rocha pertence ao lugar.
        float dust = clamp(smoothstep(0.55, 0.95, s.normal.y)*(0.30 + 0.5*patches.r) + (1.0 - smoothstep(0.10, 0.42, fragAmount.z)), 0.0, 1.0);
        vec3 soil = texture(albedoMap, vec3(py/3.4, 0)).rgb*vec3(0.60, 0.52, 0.48);
        c = mix(c, soil, dust*(1.0 - 0.45*rich));
        s.roughness = mix(s.roughness, 0.95, dust);
        s.metallic *= 1.0 - dust;
    }
    s.albedo = c;
    s.roughness = clamp(s.roughness, 0.08, 1.0);
    finalColor = vec4(shade(s, world), 1.0);
}
