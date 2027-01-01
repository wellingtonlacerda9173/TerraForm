#pragma once

// O motorista automatico: dirige o rover pelas mesmas teclas do jogador. Partilhado por test_rover.cpp e test_ato2.cpp.

#include "campaign/campaign.h"
#include "game_state.h"
#include "input.h"
#include "player_physics.h"
#include "terrain_surface.h"
#include "vehicle/rover.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <functional>
#include <queue>
#include <vector>

namespace motorista {

// Caminho por colunas em que o rover inteiro passa, do lugar dele ate' `near` metros do alvo.
inline std::vector<Vec2> plan(Vec2 from, Vec2 to, float near = 16.0f) {
    const World& w = *g_world;
    constexpr int kMargin = 260;
    const int x0 = std::max(4, (int)std::min(from.x, to.x) - kMargin), x1 = std::min(w.w - 5, (int)std::max(from.x, to.x) + kMargin);
    const int z0 = std::max(4, (int)std::min(from.y, to.y) - kMargin), z1 = std::min(w.h - 5, (int)std::max(from.y, to.y) + kMargin);
    const int nx = x1 - x0 + 1, nz = z1 - z0 + 1;
    std::vector<float> height((size_t)nx * nz);
    std::vector<uint8_t> blocked((size_t)nx * nz, 0);
    for (int z = 0; z < nz; ++z)
        for (int x = 0; x < nx; ++x) {
            height[(size_t)z * nx + x] = terrain_grid_y(w, 2 * (x0 + x), 2 * (z0 + z));
            float level = 0.0f;
            const int tx = x0 + x, tz = z0 + z;
            if (get_block_height(object_block_at(w, tx, tz)) + (float)w.stack_height_at(tx, tz) > 0.0f || w.get_ground(tx, tz) == Block::Lava ||
                terrain_water_level(w, (float)tx, (float)tz, level)) blocked[(size_t)z * nx + x] = 1;
        }
    for (const campaign::Obstacle& o : campaign::obstacles())
        for (int z = std::max(z0, (int)std::floor(o.z - o.radius)); z <= std::min(z1, (int)std::ceil(o.z + o.radius)); ++z)
            for (int x = std::max(x0, (int)std::floor(o.x - o.radius)); x <= std::min(x1, (int)std::ceil(o.x + o.radius)); ++x)
                blocked[(size_t)(z - z0) * nx + (x - x0)] = 1;
    // Custo de estar em cada coluna: longe de obstaculo e no plano sai barato.
    std::vector<float> cost((size_t)nx * nz, -1.0f);
    constexpr int kReach = 3;
    for (int z = kReach; z < nz - kReach; ++z)
        for (int x = kReach; x < nx - kReach; ++x) {
            float worst = 0.0f;
            bool shut = false;
            for (int dz = -kReach; dz <= kReach && !shut; ++dz)
                for (int dx = -kReach; dx <= kReach && !shut; ++dx) {
                    const size_t i = (size_t)(z + dz) * nx + (x + dx);
                    const float away = std::hypot((float)dx, (float)dz);
                    if (blocked[i] && away < 2.6f) shut = true;
                    if (away > 0.5f && away < 2.6f) worst = std::max(worst, std::fabs(height[i] - height[(size_t)z * nx + x]) / away);
                }
            if (!shut && worst < 0.55f) cost[(size_t)z * nx + x] = 1.0f + 14.0f * worst * worst;
        }
    const auto index = [&](Vec2 p) { return (size_t)((int)std::lround(p.y) - z0) * nx + ((int)std::lround(p.x) - x0); };
    std::vector<float> best((size_t)nx * nz, 1e30f);
    std::vector<int> parent((size_t)nx * nz, -1);
    std::priority_queue<std::pair<float, int>, std::vector<std::pair<float, int>>, std::greater<>> open;
    const size_t start = index(from);
    best[start] = 0.0f;
    open.push({0.0f, (int)start});
    int goal = -1;
    while (!open.empty()) {
        const auto [so_far, at] = open.top();
        open.pop();
        if (so_far > best[(size_t)at]) continue;
        const int x = at % nx, z = at / nx;
        if (std::hypot((float)(x + x0) - to.x, (float)(z + z0) - to.y) < near) {
            goal = at;
            break;
        }
        for (int dz = -1; dz <= 1; ++dz)
            for (int dx = -1; dx <= 1; ++dx) {
                if ((!dx && !dz) || x + dx < 0 || z + dz < 0 || x + dx >= nx || z + dz >= nz) continue;
                const size_t next = (size_t)(z + dz) * nx + (x + dx);
                if (cost[next] < 0.0f) continue;
                const float total = so_far + cost[next] * std::hypot((float)dx, (float)dz);
                if (total >= best[next]) continue;
                best[next] = total;
                parent[next] = at;
                open.push({total, (int)next});
            }
    }
    std::vector<Vec2> path;
    for (int at = goal; at >= 0; at = parent[(size_t)at]) path.push_back({(float)(at % nx + x0), (float)(at / nx + z0)});
    std::reverse(path.begin(), path.end());
    return path;
}

struct Trip { float seconds = 0.0f, top_speed = 0.0f, lowest_up = 1.0f, deepest = 0.0f, length = 0.0f, hull = 100.0f; int backed_up = 0; bool arrived = false; };

// W, A, S e D como um jogador: mira uns metros a frente no caminho e alivia na curva. `frame` roda um quadro do
// jogo; falso = ja' chegou onde queria.
inline Trip follow(const std::vector<Vec2>& path, float limit, const std::function<bool()>& frame) {
    constexpr float kDt = 1.0f / 60.0f;
    Trip trip;
    for (size_t i = 1; i < path.size(); ++i) trip.length += vec2_length(vec2_sub(path[i], path[i - 1]));
    size_t at = 0;
    float stuck = 0.0f, backing = 0.0f;
    while (trip.seconds < limit) {
        const Vec3 p = rover::state().pose.position;
        const Vec2 here{p.x, p.z};
        for (size_t i = at; i < std::min(path.size(), at + 25); ++i)
            if (vec2_length(vec2_sub(path[i], here)) < vec2_length(vec2_sub(path[at], here))) at = i;
        if (at + 3 >= path.size()) {
            trip.arrived = true;
            break;
        }
        const float speed = rover::speed();
        const auto bend_to = [&](float ahead) {
            size_t i = at;
            for (float run = 0.0f; i + 1 < path.size() && run < ahead; ++i) run += vec2_length(vec2_sub(path[i + 1], path[i]));
            const Vec2 way = vec2_sub(path[i], here);
            return std::remainder(std::atan2(way.x, way.y) * 180.0f / kPi - rover::heading(), 360.0f);     // > 0: esquerda
        };
        const float bend = bend_to(4.0f + 0.5f * std::fabs(speed)), later = bend_to(16.0f);
        const float want = std::fabs(bend) > 50.0f ? 2.0f : std::max(std::fabs(bend), std::fabs(later)) > 22.0f ? 4.5f : 9.0f;
        backing = std::max(0.0f, backing - kDt);
        const bool back = backing > 0.0f;
        simulate_key(KEY_W, !back && speed < want);
        simulate_key(KEY_S, back || speed > want + 1.5f);
        simulate_key(KEY_A, back ? bend < -4.0f : bend > 4.0f);
        simulate_key(KEY_D, back ? bend > 4.0f : bend < -4.0f);
        g_player.hp = 100;
        const bool more = frame();
        trip.seconds += kDt;
        trip.top_speed = std::max(trip.top_speed, speed);
        trip.lowest_up = std::min(trip.lowest_up, physics::rotate(rover::state().pose.rotation, {0.0f, 1.0f, 0.0f}).y);
        const Vec3 now = rover::state().pose.position;
        trip.deepest = std::max(trip.deepest, terrain_surface_y(*g_world, now.x, now.z) - (now.y - 0.30f));    // 0.30: barriga
        if (!more) {
            trip.arrived = true;
            break;
        }
        stuck = !back && std::fabs(speed) < 0.3f ? stuck + kDt : 0.0f;
        if (stuck > 2.0f) {
            stuck = 0.0f;
            backing = 1.8f;
            ++trip.backed_up;
        }
    }
    for (const int key : {KEY_W, KEY_A, KEY_S, KEY_D}) simulate_key(key, false);
    trip.hull = rover::state().hull;
    return trip;
}

}  // namespace motorista
