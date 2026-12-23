#pragma once

#include <algorithm>
#include <atomic>
#include <cmath>
#include <cstddef>
#include <thread>
#include <vector>

namespace worldgen {

struct Point {
    float x = 0.0f;
    float z = 0.0f;
};

inline float distance(Point a, Point b) { return std::hypot(a.x - b.x, a.z - b.z); }

inline float clamp01(float v) { return v < 0.0f ? 0.0f : (v > 1.0f ? 1.0f : v); }
inline float mix(float a, float b, float t) { return a + (b - a) * t; }
// 0 em `from`, 1 em `to`; aceita from > to.
inline float smooth(float from, float to, float v) {
    const float t = clamp01((v - from) / (to - from));
    return t * t * (3.0f - 2.0f * t);
}
// Minimo com a quina arredondada em `radius` metros: evita a aresta de faca entre duas formas.
inline float smooth_min(float a, float b, float radius) {
    const float t = std::max(radius - std::fabs(a - b), 0.0f) / radius;
    return std::min(a, b) - t * t * radius * 0.25f;
}
inline float smooth_max(float a, float b, float radius) { return -smooth_min(-a, -b, radius); }

template <class T>
struct Grid {
    int w = 0;
    int h = 0;
    std::vector<T> cells;

    Grid() = default;
    Grid(int width, int height, T value = T{}) : w(width), h(height), cells((size_t)width * (size_t)height, value) {}

    size_t index(int x, int y) const { return (size_t)y * (size_t)w + (size_t)x; }
    bool inside(int x, int y) const { return x >= 0 && y >= 0 && x < w && y < h; }
    T& at(int x, int y) { return cells[index(x, y)]; }
    const T& at(int x, int y) const { return cells[index(x, y)]; }
    const T& clamped(int x, int y) const { return at(std::clamp(x, 0, w - 1), std::clamp(y, 0, h - 1)); }

    float bilinear(float x, float y) const {
        const float fx = std::floor(x), fy = std::floor(y);
        const int xi = (int)fx, yi = (int)fy;
        const float tx = x - fx, ty = y - fy;
        const float top = mix(clamped(xi, yi), clamped(xi + 1, yi), tx);
        const float bottom = mix(clamped(xi, yi + 1), clamped(xi + 1, yi + 1), tx);
        return mix(top, bottom, ty);
    }

    // Catmull-Rom: passa pelos pontos e nao deixa a grade de 2 m aparecer como facetas em 1 m.
    float cubic(float x, float y) const {
        const float fx = std::floor(x), fy = std::floor(y);
        const int xi = (int)fx, yi = (int)fy;
        float wx[4], wy[4];
        cubic_weights(x - fx, wx);
        cubic_weights(y - fy, wy);
        float sum = 0.0f;
        for (int j = 0; j < 4; ++j) {
            float row = 0.0f;
            for (int i = 0; i < 4; ++i) row += clamped(xi - 1 + i, yi - 1 + j) * wx[i];
            sum += row * wy[j];
        }
        return sum;
    }

private:
    static void cubic_weights(float t, float out[4]) {
        const float t2 = t * t, t3 = t2 * t;
        out[0] = -0.5f * t3 + t2 - 0.5f * t;
        out[1] = 1.5f * t3 - 2.5f * t2 + 1.0f;
        out[2] = -1.5f * t3 + 2.0f * t2 + 0.5f * t;
        out[3] = 0.5f * t3 - 0.5f * t2;
    }
};

// Liga as celulas de uma grade ao mapa, em metros a partir do centro.
struct Frame {
    float cell = 1.0f;
    float half_x = 0.0f;
    float half_z = 0.0f;

    Point center(int i, int j) const { return {((float)i + 0.5f) * cell - half_x, ((float)j + 0.5f) * cell - half_z}; }
    float column(float x) const { return (x + half_x) / cell - 0.5f; }
    float row(float z) const { return (z + half_z) / cell - 0.5f; }
};

// Executa body(i) para i em [0, count) em varias threads. Cada tarefa so' pode escrever no que e' dela:
// e' isso que torna o mundo igual com qualquer numero de threads.
template <class Body>
void parallel_tasks(int count, int workers, const Body& body) {
    std::atomic<int> next{0};
    auto run = [&] {
        for (int i = next++; i < count; i = next++) body(i);
    };
    std::vector<std::thread> threads;
    for (int i = 1; i < std::min(workers, count); ++i) threads.emplace_back(run);
    run();
    for (std::thread& thread : threads) thread.join();
}

// body(linha) para cada linha, repartidas em faixas.
template <class Body>
void parallel_rows(int rows, int workers, const Body& body) {
    constexpr int kBand = 8;
    parallel_tasks((rows + kBand - 1) / kBand, workers, [&](int band) {
        const int last = std::min(rows, (band + 1) * kBand);
        for (int row = band * kBand; row < last; ++row) body(row);
    });
}

}  // namespace worldgen
