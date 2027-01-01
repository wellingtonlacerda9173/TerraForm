#version 330
#include "skinned.glsl"

void main() { gl_Position = mvp*vec4(skin_point(skin_matrix()), 1.0); }
