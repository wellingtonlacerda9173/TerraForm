#version 330
// Ampliação com filtro de tenda 3x3, somada ao nível de cima.
in vec2 uv;
out vec3 finalColor;
uniform sampler2D sourceMap;

void main()
{
    vec2 t = 1.0/vec2(textureSize(sourceMap, 0));
    vec3 c = textureLod(sourceMap, uv, 0.0).rgb*4.0;
    c += (textureLod(sourceMap, uv + vec2(t.x, 0.0), 0.0).rgb + textureLod(sourceMap, uv - vec2(t.x, 0.0), 0.0).rgb
        + textureLod(sourceMap, uv + vec2(0.0, t.y), 0.0).rgb + textureLod(sourceMap, uv - vec2(0.0, t.y), 0.0).rgb)*2.0;
    c += textureLod(sourceMap, uv + t, 0.0).rgb + textureLod(sourceMap, uv - t, 0.0).rgb
       + textureLod(sourceMap, uv + vec2(t.x, -t.y), 0.0).rgb + textureLod(sourceMap, uv + vec2(-t.x, t.y), 0.0).rgb;
    finalColor = c/16.0;
}
