#include "frontend_art.h"
#include "raylib_platform.h"
#include <algorithm>
#include <cmath>
#include <cstdint>

namespace {
Texture2D planet{};

uint32_t hash_star(uint32_t x) {
    x ^= x >> 16;
    x *= 0x7feb352du;
    x ^= x >> 15;
    x *= 0x846ca68bu;
    return x ^ (x >> 16);
}

void ensure_planet() {
    if (planet.id) return;
    constexpr int size = 384;
    Image image = GenImageColor(size, size, BLANK);
    Color* pixels = (Color*)image.data;
    for (int j = 0; j < size; ++j) for (int i = 0; i < size; ++i) {
        float x = (i + 0.5f) * 2.0f / size - 1.0f;
        float y = (j + 0.5f) * 2.0f / size - 1.0f;
        float d = x*x + y*y;
        if (d >= 1.0f) continue;
        float z = std::sqrt(1.0f - d);
        float light = std::clamp(0.13f - 0.53f*x - 0.36f*y + 0.78f*z, 0.09f, 1.0f);
        float land = std::sin(7*x + 3*z) + 0.50f*std::sin(15*y - 6*x)
                   + 0.24f*std::sin(31*x + 21*y) + 0.11f*std::sin(73*y - 42*x);
        float grain = 0.94f + 0.06f * (float)(hash_star((uint32_t)(j*size+i)) & 255u)/255.0f;
        float r = land > 0.05f ? 0.77f : 0.16f;
        float g = land > 0.05f ? 0.39f : 0.37f;
        float b = land > 0.05f ? 0.23f : 0.56f;
        if (std::fabs(y) > 0.88f + land*0.025f) { r = 0.80f; g = 0.85f; b = 0.89f; }
        float rim = std::pow(1.0f-z, 4.0f) * light;
        auto channel = [](float v) { return (unsigned char)std::clamp(v*255.0f, 0.0f, 255.0f); };
        pixels[j*size+i] = {channel(r*light*grain + rim*0.16f), channel(g*light*grain + rim*0.40f),
                            channel(b*light*grain + rim*0.64f), 255};
    }
    planet = LoadTextureFromImage(image);
    UnloadImage(image);
    SetTextureFilter(planet, TEXTURE_FILTER_BILINEAR);
}
}

void draw_frontend_backdrop(int width, int height) {
    DrawRectangleGradientV(0, 0, width, height, Color{8, 16, 29, 255}, Color{24, 19, 30, 255});
    for (uint32_t i = 0; i < 125; ++i) {
        uint32_t a = hash_star(i * 2u + 19u), b = hash_star(i * 2u + 20u);
        int x = (int)(a % (uint32_t)std::max(1, width));
        int y = (int)(b % (uint32_t)std::max(1, height));
        unsigned char alpha = (unsigned char)(45 + (a & 95u));
        DrawPixel(x, y, Color{175, 205, 230, alpha});
    }
    if (width < 760 || height < 440) return;
    ensure_planet();
    float radius = std::min(width * 0.205f, height * 0.34f);
    Vector2 center{width * 0.29f, height * 0.48f};
    DrawCircleV(center, radius * 1.035f, Color{54, 113, 160, 75});
    DrawCircleLines((int)center.x, (int)center.y, radius * 1.11f, Color{72, 119, 151, 100});
    DrawCircleLines((int)center.x, (int)center.y, radius * 1.17f, Color{72, 119, 151, 45});
    DrawTexturePro(planet, Rectangle{0, 0, (float)planet.width, (float)planet.height},
                   Rectangle{center.x-radius, center.y-radius, radius*2, radius*2},
                   Vector2{0, 0}, 0, WHITE);
}

void shutdown_frontend_art() {
    if (planet.id) UnloadTexture(planet);
    planet = {};
}
