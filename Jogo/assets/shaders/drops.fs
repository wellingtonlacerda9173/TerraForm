#version 330
in vec2 across;
in float strength;
uniform vec4 uColor;
out vec4 finalColor;

void main()
{
    float soft = (1.0 - across.x*across.x)*(1.0 - across.y*across.y);
    finalColor = vec4(uColor.rgb, uColor.a*strength*soft);
}
