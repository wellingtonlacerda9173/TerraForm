#version 330
// Caminho simples do motor (gfx::Options::enabled falso): sem bloco Frame, então sem deslizar entre níveis.
layout(location = 0) in vec2 groundHeight;
layout(location = 1) in vec4 groundNormal;
layout(location = 2) in vec4 groundPlace;
uniform mat4 mvp;
uniform vec4 uCopy;
out vec3 fragNormal;
out vec2 fragMap;

void main()
{
    fragNormal = groundNormal.xyz;
    fragMap = groundPlace.zw*32.0 + groundPlace.xy*0.5;
    vec2 at = fragMap*uCopy.xy + uCopy.zw;
    gl_Position = mvp*vec4(at.x, groundHeight.x, at.y, 1.0);
}
