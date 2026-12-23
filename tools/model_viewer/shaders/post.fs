#version 330

// Correção de tom (ACES, ajuste de Stephen Hill) e redução da superamostragem.
// A média é feita depois da correção de tom: borda de brilho forte não serrilha.

in vec2 fragTexCoord;
out vec4 finalColor;

uniform sampler2D texture0;
uniform float exposure;
uniform int samples;        // superamostragem por eixo

vec3 aces(vec3 c)
{
    const mat3 a = mat3(0.59719, 0.07600, 0.02840, 0.35458, 0.90834, 0.13383, 0.04823, 0.01566, 0.83777);
    const mat3 b = mat3(1.60475, -0.10208, -0.00327, -0.53108, 1.10813, -0.07276, -0.07367, -0.00605, 1.07602);
    c = a*c;
    c = (c*(c + 0.0245786) - 0.000090537)/(c*(0.983729*c + 0.4329510) + 0.238081);
    return clamp(b*c, 0.0, 1.0);
}

void main()
{
    ivec2 p = ivec2(fragTexCoord*vec2(textureSize(texture0, 0)))/samples*samples;
    vec3 c = vec3(0.0);
    for (int y = 0; y < samples; y++)
        for (int x = 0; x < samples; x++)
            c += aces(texelFetch(texture0, p + ivec2(x, y), 0).rgb*exposure);
    c /= float(samples*samples);
    finalColor = vec4(mix(c*12.92, 1.055*pow(c, vec3(1.0/2.4)) - 0.055, step(0.0031308, c)), 1.0);
}
