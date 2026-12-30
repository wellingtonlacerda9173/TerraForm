#version 330
#include "frame.glsl"
// Gotas e grãos sem estado: cada um é um risco preso ao mundo, que dá a volta numa caixa em torno do olho.

uniform mat4 mvp;
uniform vec3 uBox, uVelocity, uTravel;
uniform vec2 uShape;            // largura e comprimento, em metros
out vec2 across;                // -1..1 na largura e no comprimento
out float strength;

uvec3 hash(uvec3 v)
{
    v = v*1664525u + 1013904223u;
    v.x += v.y*v.z; v.y += v.z*v.x; v.z += v.x*v.y;
    v ^= v >> 16u;
    v.x += v.y*v.z; v.y += v.z*v.x; v.z += v.x*v.y;
    return v;
}

void main()
{
    uint id = uint(gl_VertexID/6);
    int corner = gl_VertexID%6;
    vec2 q = vec2(corner == 1 || corner == 2 || corner == 4 ? 1.0 : -1.0, corner == 2 || corner == 4 || corner == 5 ? 1.0 : -1.0);
    vec3 seed = vec3(hash(uvec3(id, id >> 4u, 7u)) & 0xFFFFu)/65536.0;
    float pace = (16.0 + floor(9.0*fract(seed.x*7.0 + seed.y*13.0)))/20.0;    // 0,8 a 1,2, em vinte avos: uTravel emenda
    vec3 at = mod(seed*uBox + uTravel*pace - uCameraPos, uBox) - 0.5*uBox;

    vec3 along = normalize(uVelocity), side = cross(along, at);
    side /= max(length(side), 1e-3);
    float dist = length(at), pixel = 2.0*uLens.y/uResolution.y*dist;
    float width = max(uShape.x, 1.1*pixel);     // fino demais piscaria: engrossa e clareia
    vec3 offset = at + side*(0.5*width*q.x) + along*(0.5*uShape.y*q.y);
    across = q;
    vec3 rim = abs(at)/(0.5*uBox);
    strength = uShape.x/width*smoothstep(1.4, 4.0, dist)*(1.0 - smoothstep(0.75, 1.0, max(rim.x, max(rim.y, rim.z))));
    gl_Position = mvp*vec4(uCameraPos + offset, 1.0);
}
