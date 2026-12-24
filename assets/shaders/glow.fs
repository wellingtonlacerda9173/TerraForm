#version 330
#include "lighting.glsl"
// Brilho somado à cena (feixe, halo, chama): a cor é a que deve aparecer na tela e a névoa a apaga.

in vec2 fragTexCoord;
in vec4 fragColor;
in vec3 fragOffset;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
out vec4 finalColor;

void main()
{
    vec4 c = texture(texture0, fragTexCoord)*colDiffuse*fragColor;
    // A correção de tom leva 0,0033 a preto: sem descontar, a borda transparente do halo apareceria.
    vec3 light = max(from_display(min(c.rgb*c.a, 1.0)) - 0.0033, 0.0)/uExposure;
    finalColor = vec4(light*(1.0 - fog_amount(uCameraPos + fragOffset)), 1.0);
}
