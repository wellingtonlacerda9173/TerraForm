#version 330
#include "frame.glsl"
#include "color.glsl"
// Céu desenhado em modo imediato, com cores de tela: não recebe luz nem névoa.

in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
out vec4 finalColor;

void main()
{
    vec4 c = texture(texture0, fragTexCoord)*colDiffuse*fragColor;
    finalColor = vec4(from_display(c.rgb)/uExposure, c.a);
}
