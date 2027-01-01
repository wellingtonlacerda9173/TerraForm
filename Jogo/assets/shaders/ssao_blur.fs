#version 330
out vec2 finalColor;
uniform sampler2D aoMap;

void main()
{
    ivec2 at = ivec2(gl_FragCoord.xy), last = textureSize(aoMap, 0) - 1;
    float z = texelFetch(aoMap, at, 0).g;
    if (z > 80.0) { finalColor = vec2(1.0, z); return; }
    float sum = 0.0, weight = 1e-4;
    for (int y = -2; y < 2; y++)
        for (int x = -2; x < 2; x++)
        {
            vec2 s = texelFetch(aoMap, clamp(at + ivec2(x, y), ivec2(0), last), 0).rg;
            float w = max(1.0 - abs(s.g - z)/(0.03*z + 0.08), 0.0);
            sum += s.r*w;
            weight += w;
        }
    finalColor = vec2(sum/weight, z);
}
