#version 330
in vec2 fragUv;
uniform sampler2D plantMap;

void main()
{
    if (texture(plantMap, fragUv).a < 0.5) discard;
}
