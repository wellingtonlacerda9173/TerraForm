#include "worldgen/noise_field.h"

#include "worldgen/random.h"

#include <algorithm>
#include <cmath>

namespace worldgen {

namespace {

constexpr int kDirections = 16;

struct Direction { float x, y; };

// Cossenos e senos de 16 angulos, com um desvio para nenhum cair no eixo da grade.
const Direction kGradient[kDirections] = {
    { 0.9952f,  0.0980f}, { 0.8819f,  0.4714f}, { 0.6344f,  0.7730f}, { 0.2903f,  0.9569f},
    {-0.0980f,  0.9952f}, {-0.4714f,  0.8819f}, {-0.7730f,  0.6344f}, {-0.9569f,  0.2903f},
    {-0.9952f, -0.0980f}, {-0.8819f, -0.4714f}, {-0.6344f, -0.7730f}, {-0.2903f, -0.9569f},
    { 0.0980f, -0.9952f}, { 0.4714f, -0.8819f}, { 0.7730f, -0.6344f}, { 0.9569f, -0.2903f},
};

float corner(int xi, int yi, uint32_t seed, float dx, float dy) {
    const Direction& g = kGradient[hash2(xi, yi, seed) & (kDirections - 1)];
    return g.x * dx + g.y * dy;
}

float fade(float t) { return t * t * t * (t * (t * 6.0f - 15.0f) + 10.0f); }

}  // namespace

NoiseField::NoiseField(uint32_t seed, uint32_t stream) : seed_(Rng(seed, stream).next()) {}

float NoiseField::at(float x, float y) const {
    const float fx = std::floor(x), fy = std::floor(y);
    const int xi = (int)fx, yi = (int)fy;
    const float dx = x - fx, dy = y - fy;
    const float u = fade(dx), v = fade(dy);
    const float a = corner(xi, yi, seed_, dx, dy);
    const float b = corner(xi + 1, yi, seed_, dx - 1.0f, dy);
    const float c = corner(xi, yi + 1, seed_, dx, dy - 1.0f);
    const float d = corner(xi + 1, yi + 1, seed_, dx - 1.0f, dy - 1.0f);
    const float top = a + u * (b - a);
    const float bottom = c + u * (d - c);
    return (top + v * (bottom - top)) * 1.45f;
}

float NoiseField::fbm(float x, float y, int octaves) const {
    float sum = 0.0f, weight = 1.0f, total = 0.0f;
    for (int i = 0; i < octaves; ++i) {
        sum += at(x, y) * weight;
        total += weight;
        weight *= 0.5f;
        const float rx = (x * 0.80f - y * 0.60f) * 2.03f + 17.3f;
        y = (x * 0.60f + y * 0.80f) * 2.03f - 9.1f;
        x = rx;
    }
    return sum / total * 1.25f;
}

float NoiseField::ridged(float x, float y, int octaves) const {
    float sum = 0.0f, weight = 1.0f, total = 0.0f, carry = 1.0f;
    for (int i = 0; i < octaves; ++i) {
        float ridge = 1.0f - std::fabs(at(x, y));
        ridge *= ridge * carry;
        sum += ridge * weight;
        total += weight;
        carry = std::clamp(ridge * 1.6f, 0.0f, 1.0f);   // detalhe so' em cima da crista, vale liso
        weight *= 0.5f;
        const float rx = (x * 0.80f - y * 0.60f) * 2.03f + 31.7f;
        y = (x * 0.60f + y * 0.80f) * 2.03f + 11.9f;
        x = rx;
    }
    return sum / total;
}

}  // namespace worldgen
