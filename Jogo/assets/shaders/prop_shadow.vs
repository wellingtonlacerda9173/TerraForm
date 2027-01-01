#version 330
#include "prop.glsl"

void main() { gl_Position = mvp*vec4(prop_point(), 1.0); }
