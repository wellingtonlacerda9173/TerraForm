#version 330
#include "frame.glsl"
#include "plant.glsl"

out vec2 fragUv;

void main()
{
    gl_Position = mvp*vec4(plant_vertex().at, 1.0);
    fragUv = vertexTexCoord;
}
