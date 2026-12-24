#version 330
in vec3 plainColor;
out vec4 finalColor;

void main() { finalColor = vec4(plainColor, 1.0); }
