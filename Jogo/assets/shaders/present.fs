#version 330
// Última passada, já na resolução da janela: antisserrilhado (FXAA 3.11, de Timothy Lottes) e, quando a cena
// é menor que a janela, ampliação que mantém o contorno nítido.

in vec2 uv;
out vec4 finalColor;
uniform sampler2D imageMap;     // luminância no alfa
uniform float uEnlarge;         // 1 quando a cena é menor que a janela

const int STEPS = 9;
const float STEP[9] = float[9](1.0, 1.0, 1.0, 1.0, 1.5, 2.0, 2.0, 4.0, 8.0);

// Ampliação cúbica (Catmull-Rom) em 5 leituras, sem passar dos vizinhos: nítida e sem halo.
vec3 enlarged(vec2 at)
{
    vec2 size = vec2(textureSize(imageMap, 0)), p = at*size, c = floor(p - 0.5) + 0.5, f = p - c;
    vec2 w0 = f*(-0.5 + f*(1.0 - 0.5*f)), w1 = 1.0 + f*f*(-2.5 + 1.5*f);
    vec2 w2 = f*(0.5 + f*(2.0 - 1.5*f)), w3 = f*f*(-0.5 + 0.5*f), w12 = w1 + w2;
    vec2 mid = (c + w2/w12)/size, low = (c - 1.0)/size, high = (c + 2.0)/size;
    vec3 m = textureLod(imageMap, mid, 0.0).rgb;
    vec3 l = textureLod(imageMap, vec2(low.x, mid.y), 0.0).rgb, r = textureLod(imageMap, vec2(high.x, mid.y), 0.0).rgb;
    vec3 d = textureLod(imageMap, vec2(mid.x, low.y), 0.0).rgb, u = textureLod(imageMap, vec2(mid.x, high.y), 0.0).rgb;
    float wl = w0.x*w12.y, wr = w3.x*w12.y, wd = w12.x*w0.y, wu = w12.x*w3.y, wm = w12.x*w12.y;
    vec3 sharp = (m*wm + l*wl + r*wr + d*wd + u*wu)/(wm + wl + wr + wd + wu);
    return clamp(sharp, min(m, min(min(l, r), min(d, u))), max(m, max(max(l, r), max(d, u))));
}

vec3 picture(vec2 at) { return uEnlarge > 0.0 ? enlarged(at) : textureLod(imageMap, at, 0.0).rgb; }

float luma(vec2 at) { return textureLod(imageMap, at, 0.0).a; }

vec3 smooth_edges()
{
    vec2 t = 1.0/vec2(textureSize(imageMap, 0));
    vec4 here = textureLod(imageMap, uv, 0.0);
    float c = here.a;
    float d = luma(uv - vec2(0.0, t.y)), u = luma(uv + vec2(0.0, t.y));
    float l = luma(uv - vec2(t.x, 0.0)), r = luma(uv + vec2(t.x, 0.0));
    float low = min(c, min(min(d, u), min(l, r))), high = max(c, max(max(d, u), max(l, r)));
    float range = high - low;
    if (range < max(0.03, high*0.125)) return picture(uv);

    float dl = luma(uv - t), ur = luma(uv + t);
    float ul = luma(uv + vec2(-t.x, t.y)), dr = luma(uv + vec2(t.x, -t.y));
    float across = abs(dl + ul - 2.0*l) + 2.0*abs(d + u - 2.0*c) + abs(dr + ur - 2.0*r);
    float along = abs(ul + ur - 2.0*u) + 2.0*abs(l + r - 2.0*c) + abs(dl + dr - 2.0*d);
    bool horizontal = across >= along;

    float n1 = horizontal ? d : l, n2 = horizontal ? u : r;
    float g1 = abs(n1 - c), g2 = abs(n2 - c);
    float jump = 0.25*max(g1, g2);
    float side = g1 >= g2 ? -1.0 : 1.0;
    float edge = 0.5*(c + (g1 >= g2 ? n1 : n2));
    vec2 normal = horizontal ? vec2(0.0, side*t.y) : vec2(side*t.x, 0.0);
    vec2 walk = horizontal ? vec2(t.x, 0.0) : vec2(0.0, t.y);

    // Anda pela borda para os dois lados até ela acabar; a distância ao fim diz quanto deslocar.
    vec2 a = uv + 0.5*normal - walk, b = uv + 0.5*normal + walk;
    float ea = luma(a) - edge, eb = luma(b) - edge;
    for (int i = 1; i < STEPS && (abs(ea) < jump || abs(eb) < jump); i++)
    {
        if (abs(ea) < jump) { a -= walk*STEP[i]; ea = luma(a) - edge; }
        if (abs(eb) < jump) { b += walk*STEP[i]; eb = luma(b) - edge; }
    }
    float da = horizontal ? uv.x - a.x : uv.y - a.y, db = horizontal ? b.x - uv.x : b.y - uv.y;
    bool turns = ((da < db ? ea : eb) < 0.0) != (c < edge);
    float shift = turns ? 0.5 - min(da, db)/(da + db) : 0.0;

    // Detalhe menor que um pixel não tem borda para seguir: mistura com a média dos vizinhos.
    float mean = (2.0*(d + u + l + r) + dl + ul + ur + dr)/12.0;
    float fine = smoothstep(0.0, 1.0, clamp(abs(mean - c)/range, 0.0, 1.0));
    return picture(uv + normal*max(shift, fine*fine*0.6));
}

void main()
{
    float grain = fract(52.9829189*fract(dot(gl_FragCoord.xy, vec2(0.06711056, 0.00583715))));
    finalColor = vec4(smooth_edges() + (grain - 0.5)/255.0, 1.0);
}
