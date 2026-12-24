#version 330
#include "frame.glsl"
#include "skinned.glsl"

out vec3 fragOffset;            // do olho ao ponto
out vec3 fragNormal;            // mundo
out vec3 fragBind;              // pose de repouso: prende o relevo miúdo ao corpo
out vec3 fragBindNormal;
out vec4 fragColor;
out float fragWear;
flat out int fragMaterial;

void main()
{
    mat3x4 m = skin_matrix();
    vec3 local = skin_point(m);
    fragOffset = local + (uOrigin - uCameraPos);
    fragNormal = vec4(bindNormal, 0.0)*m;
    fragBind = bindPosition;
    fragBindNormal = bindNormal;
    fragColor = bindColor;
    fragWear = bindMaterial.y;
    fragMaterial = int(bindMaterial.x*16.0);
    gl_Position = mvp*vec4(local, 1.0);
}
