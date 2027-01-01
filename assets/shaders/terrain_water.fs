#version 330
#include "lighting.glsl"
#include "terrain_water.glsl"

in vec3 fragOffset;
in float fragDepth;
in vec2 fragMap;
uniform vec2 uWaterFade;        // onde o material do solo distante assume a água
out vec4 finalColor;

void main()
{
    float dist = length(fragOffset);
    vec4 c = water_surface(uCameraPos + fragOffset, fragMap, fragDepth, dist);
    finalColor = vec4(c.rgb, c.a*(1.0 - smoothstep(uWaterFade.x, uWaterFade.y, dist)));
}
