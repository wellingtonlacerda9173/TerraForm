#version 330
#include "frame.glsl"
// Afloramento de minério. Espelho de RockVertex em src/terrain/rocks.h.

layout(location = 0) in vec3 rockPosition;
layout(location = 1) in vec4 rockNormal;        // e oclusão
layout(location = 2) in vec4 rockOre;           // minério, quantidade, ponta de cristal, altura
uniform mat4 mvp;
uniform vec2 uSlide;            // distâncias em que afunda no solo até sumir

out vec3 fragOffset;
out vec4 fragNormal;
flat out int fragOre;
out vec3 fragAmount;

void main()
{
    vec3 p = rockPosition;
    p.y -= 1.6*smoothstep(uSlide.x, uSlide.y, distance(p, uCameraPos));
    fragOffset = p - uCameraPos;
    fragNormal = rockNormal;
    fragOre = int(rockOre.x + 0.5);
    fragAmount = rockOre.yzw/255.0;
    gl_Position = mvp*vec4(p, 1.0);
}
