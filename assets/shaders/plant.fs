#version 330
in vec2 fragUv;
in vec3 fragLight;
in vec4 fragAir;
uniform sampler2D plantMap;
out vec4 finalColor;

void main()
{
    finalColor = vec4(texture(plantMap, fragUv).rgb*fragLight*fragAir.a + fragAir.rgb, 1.0);
}
