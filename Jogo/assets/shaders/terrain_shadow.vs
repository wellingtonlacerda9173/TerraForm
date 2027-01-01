#version 330
#include "terrain_vertex.glsl"

void main() { gl_Position = mvp*vec4(ground_point(), 1.0); }
