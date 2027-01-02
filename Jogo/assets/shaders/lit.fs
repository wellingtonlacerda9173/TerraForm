#version 330
#include "lighting.glsl"
// Material comum: cor da textura vezes cor de vértice. Vale para o lote e para as malhas simples.

in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragNormal;
in vec3 fragOffset;         // do olho ao ponto: perto da câmera é mais preciso que a posição no mundo
uniform sampler2D texture0;
uniform vec4 colDiffuse;
out vec4 finalColor;

// Peça sem normal: usa a do plano do triângulo, virada para quem olha (o descarte de faces é desligado).
vec3 face_normal(vec3 offset)
{
    vec3 n = unit(cross(dFdx(offset), dFdy(offset)), -normalize(offset));       // linha não tem área nem normal
    return dot(n, offset) > 0.0 ? -n : n;
}

void main()
{
    // Peça que brilha soma 4 por nível em u (gfx::emissive). Vai na coordenada de textura para não
    // descarregar o lote a cada lâmpada; o +1 absorve o erro de interpolação.
    float glow = floor((fragTexCoord.x + 1.0)*0.25);
    vec4 c = texture(texture0, vec2(fragTexCoord.x - 4.0*glow, fragTexCoord.y))*colDiffuse*fragColor;

    Surface s;
    vec3 face = face_normal(fragOffset);        // fora da escolha: derivada dentro de desvio é indefinida
    s.normal = dot(fragNormal, fragNormal) > 0.1 ? normalize(fragNormal) : face;
    s.roughness = 0.85;
    s.metallic = 0.0;
    s.ao = 1.0;
    s.albedo = glow > 0.0 ? vec3(0.0) : to_linear(c.rgb);
    s.emissive = glow > 0.0 ? from_display(c.rgb)*exp2(1.5*(glow - 1.0))/uExposure : vec3(0.0);
    finalColor = vec4(shade(s, uCameraPos + fragOffset), c.a);
}
