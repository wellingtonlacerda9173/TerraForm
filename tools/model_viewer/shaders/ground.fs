#version 330

in vec3 fragPosition;
out vec4 finalColor;

uniform float reach;   // alcance do chao: 1 = personagem do tamanho de uma pessoa, visto de perto
uniform float contact; // raio da mancha de contato

#include "lighting.glsl"

void main()
{
    Surface s = Surface(groundColor*0.9, 0.95, 0.0, vec3(0.0, 1.0, 0.0), 1.0, vec3(0.0));
    // Mancha de contato: o ambiente do chão não sabe que há um corpo em cima dele.
    s.ao = mix(0.45, 1.0, smoothstep(0.05, 0.55, length(fragPosition.xz)/contact));
    vec3 c = shade(s, fragPosition);
    vec3 d = normalize(fragPosition - cameraPosition);
    finalColor = vec4(mix(c, environment(vec3(d.x, 0.02, d.z), 0.5), smoothstep(1.5, 7.0, length(fragPosition.xz)/reach)), 1.0);
}
