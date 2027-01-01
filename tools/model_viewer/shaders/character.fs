#version 330

in vec3 fragPosition;
in vec3 fragNormal;
in vec3 fragBindPosition;
in vec3 fragBindNormal;
in vec4 fragColor;
in float fragWear;
flat in int fragMaterial;

out vec4 finalColor;

#include "lighting.glsl"
#include "character_material.glsl"

uniform int debugChannel; // 0 = imagem final; o resto só existe para conferir o modelo

vec3 debug_view(Surface s)
{
    if (debugChannel == 1) return vec3(fragColor.a);
    if (debugChannel == 2) return s.normal*0.5 + 0.5;
    if (debugChannel == 3) return vec3(fragWear);
    if (debugChannel == 4) return 0.55 + 0.45*cos(6.2832*(float(fragMaterial)*0.37 + vec3(0.0, 0.33, 0.67)));
    if (debugChannel == 6 && !gl_FrontFacing) return vec3(1.0, 0.0, 1.0);
    return vec3(0.6)*(0.25 + 0.75*max(dot(normalize(fragNormal), normalize(vec3(0.4, 0.7, 0.5))), 0.0));
}

void main()
{
    Surface s = character_surface(fragMaterial, to_linear(fragColor.rgb), fragColor.a, fragWear,
                                  fragPosition, normalize(fragNormal), fragBindPosition, normalize(fragBindNormal));
    finalColor = vec4(debugChannel == 0 ? shade(s, fragPosition) : to_linear(debug_view(s)), 1.0);
}
