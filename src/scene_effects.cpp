#include "scene_effects.h"
#include "raylib_platform.h"

namespace {
RenderTexture2D scene{};
Shader grade{};
bool attempted = false;
int scene_w = 0, scene_h = 0, pixel_location = -1, strength_location = -1;
const char* fragment = R"GLSL(
#version 330
in vec2 fragTexCoord;
in vec4 fragColor;
uniform sampler2D texture0;
uniform vec4 colDiffuse;
uniform vec2 pixelSize;
uniform vec2 strength;
out vec4 finalColor;
void main() {
    vec3 c = texture(texture0, fragTexCoord).rgb;
    vec2 d = pixelSize * 2.0;
    vec3 glow = max(texture(texture0, fragTexCoord + vec2(d.x, 0)).rgb - 0.72, 0.0)
              + max(texture(texture0, fragTexCoord - vec2(d.x, 0)).rgb - 0.72, 0.0)
              + max(texture(texture0, fragTexCoord + vec2(0, d.y)).rgb - 0.72, 0.0)
              + max(texture(texture0, fragTexCoord - vec2(0, d.y)).rgb - 0.72, 0.0);
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    c = mix(vec3(l), c, 1.12);
    c *= mix(vec3(0.91, 0.97, 1.07), vec3(1.06, 1.01, 0.94), smoothstep(0.12, 0.82, l));
    c += glow * strength.x * 0.33;
    vec2 p = fragTexCoord * 2.0 - 1.0;
    c *= 1.0 - strength.y * smoothstep(0.45, 1.55, dot(p, p));
    finalColor = vec4(clamp(c, 0.0, 1.0), 1.0) * fragColor * colDiffuse;
}
)GLSL";
}

bool begin_scene_effects(int width, int height, float bloom, float vignette) {
    if (!attempted) {
        attempted = true;
        grade = LoadShaderFromMemory(nullptr, fragment);
        if (grade.id == rlGetShaderIdDefault() || grade.id == 0) return false;
        pixel_location = GetShaderLocation(grade, "pixelSize");
        strength_location = GetShaderLocation(grade, "strength");
    }
    if (!grade.id || grade.id == rlGetShaderIdDefault() || pixel_location < 0 || width <= 0 || height <= 0) return false;
    if (scene_w != width || scene_h != height) {
        if (scene.id) UnloadRenderTexture(scene);
        scene = LoadRenderTexture(width, height);
        scene_w = width; scene_h = height;
        if (!scene.id) { scene_w = scene_h = 0; return false; }
        SetTextureFilter(scene.texture, TEXTURE_FILTER_BILINEAR);
    }
    float pixel[2] = {1.0f / width, 1.0f / height};
    SetShaderValue(grade, pixel_location, pixel, SHADER_UNIFORM_VEC2);
    float strength[2] = {bloom, vignette};
    SetShaderValue(grade, strength_location, strength, SHADER_UNIFORM_VEC2);
    BeginTextureMode(scene);
    ClearBackground(Color{8, 16, 29, 255});
    return true;
}

void end_scene_effects() {
    EndTextureMode();
    BeginShaderMode(grade);
    DrawTextureRec(scene.texture, Rectangle{0, 0, (float)scene_w, -(float)scene_h}, Vector2{0, 0}, WHITE);
    EndShaderMode();
}

void shutdown_scene_effects() {
    if (scene.id) UnloadRenderTexture(scene);
    if (grade.id && grade.id != rlGetShaderIdDefault()) UnloadShader(grade);
    scene = {}; grade = {}; attempted = false; scene_w = scene_h = 0; pixel_location = -1;
}
