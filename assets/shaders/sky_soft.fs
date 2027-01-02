#version 330
#include "frame.glsl"
#include "sky.glsl"
#include "sky_turn.glsl"
// O que o céu tem de macio e caro, nuvens e Via Láctea, em meia resolução. sky.fs põe por cima do resto:
// rgb é a luz, já com a cobertura descontada, e a é quanto deixa passar.

in vec3 ray;
out vec4 finalColor;

uniform float uGalaxy;          // brilho da Via Láctea

// Cúmulos: fatias finas de uma camada, mais estreitas para cima, iluminadas pelo lado do sol. Devolve luz e quanto
// deixa passar.
vec4 clouds(vec3 d, float pixel, vec3 air_color)
{
    const int SLICES = 10;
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
        float a = smoothstep(0.0, 0.30, body)*0.495;
        vec3 lit = beam*exp(-5.0*shade - 0.8*(1.0 - t)) + mix(below, above, t);
        sum += lit*(clear*a);
        clear *= 1.0 - a;
    }
    // Longe, a nuvem também some no ar.
    float air = exp(-reach*0.00016)*seen;
    sum = mix(air_color*(1.0 - clear), sum, air);
    return vec4(sum*seen, 1.0 - (1.0 - clear)*seen);
}

// Via Láctea: faixa irregular, com um rasgo escuro no meio.
vec3 galaxy(vec3 s)
{
    vec3 c = vec3(0.0);
    const vec3 GALAXY = vec3(0.6428, 0.6428, 0.4167);
    float lat = dot(s, GALAXY);
    if (abs(lat) < 0.5)
    {
        vec2 at = vec2(dot(s, normalize(cross(GALAXY, POLE))), dot(s, normalize(cross(GALAXY, cross(GALAXY, POLE)))));
        float cloud = textureLod(skyMap, at*0.55 + lat*0.9, 1.0).b, dust = textureLod(skyMap, at*1.1 + vec2(0.3, lat*1.7), 1.5).b;
        float core = 0.45 + 0.55*smoothstep(-0.6, 1.0, at.x);
        float rift = lat*9.0 + 0.9*(dust - 0.5);
        float band = exp(-lat*lat*26.0)*(0.25 + 1.1*cloud) - 0.9*exp(-rift*rift)*smoothstep(0.35, 0.75, dust);
        c = mix(vec3(0.056, 0.066, 0.104), vec3(0.118, 0.100, 0.086), core*cloud)*(max(band, 0.0)*core);
    }
    return c;
}

void main()
{
    vec3 d = normalize(ray);
    finalColor = vec4(0.0, 0.0, 0.0, 1.0);
    if (d.y < -0.01) return;
    finalColor = clouds(d, 4.0*uLens.y/uResolution.y, sky_color(d));
    if (uGalaxy > 0.0)
        finalColor.rgb += galaxy(turned(d))*(uGalaxy*finalColor.a*exp(-0.34*uSkyHaze*exp(-max(d.y, 0.0)*7.0)));
}
