#version 330
#include "frame.glsl"
#include "prop.glsl"

out vec3 fragOffset;            // do olho ao ponto
out vec3 fragNormal;            // mundo
out vec3 fragBind;              // pose de repouso: prende o relevo miúdo à peça
out vec3 fragBindNormal;
out vec3 fragBindRay;           // o olhar, na pose de repouso: a sala atrás da janela
out vec4 fragColor;
out float fragWear;
flat out int fragMaterial;
flat out vec4 fragLook;

void main()
{
    vec3 local = prop_point();
    fragOffset = local + (uOrigin - uCameraPos);
    fragNormal = prop_direction(bindNormal);
    fragBind = bindPosition;
    fragBindNormal = bindNormal;
    // Giro e escala uniforme: a transposta desfaz os dois, a menos do comprimento.
    fragBindRay = (part_matrix()*(place_matrix()*fragOffset).xyz).xyz;
    fragColor = bindColor;
    fragWear = bindMaterial.y;
    fragMaterial = int(bindMaterial.x*16.0);
    fragLook = placeLook;
    gl_Position = mvp*vec4(local, 1.0);
}
