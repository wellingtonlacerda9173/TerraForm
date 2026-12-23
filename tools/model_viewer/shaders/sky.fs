#version 330

in vec3 fragPosition;
out vec4 finalColor;

#include "lighting.glsl"

void main() { finalColor = vec4(environment(normalize(fragPosition - cameraPosition), 0.004), 1.0); }
