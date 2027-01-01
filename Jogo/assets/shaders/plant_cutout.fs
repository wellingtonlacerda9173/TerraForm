#version 330
in vec2 fragUv;
in vec3 fragLight;
in float fragNear;
in vec4 fragAir;
uniform sampler2D plantMap;
out vec4 finalColor;

void main()
{
    vec4 leaf = texture(plantMap, fragUv);
    if (leaf.a < mix(1.1, 0.5, fragNear)) discard;
    finalColor = vec4(leaf.rgb*fragLight*fragAir.a + fragAir.rgb, 1.0);
}
