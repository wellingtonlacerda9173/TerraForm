#include "verify_places.h"

#include "math_core.h"
#include "verify_scenes.h"   // SceneError
#include "world.h"
#include "terrain_surface.h"

#include <algorithm>
#include <cmath>
#include <limits>
#include <string>

extern int g_base_x;
extern int g_base_y;

namespace {

// Olho aproximado da camera em terceira pessoa: atras e acima do jogador.
constexpr float kEyeBack = 5.0f;
constexpr float kEyeUp = 2.5f;

// Metade do angulo em que o assunto conta como enquadrado, e ate onde o terreno aparece sem nevoa.
constexpr float kFramedHalfAngle = 38.0f;
constexpr float kVisibleRange = 95.0f;

constexpr int kHeadings = 32;

float to_radians(float degrees) { return degrees * (kPi / 180.0f); }

float angle_difference(float a, float b) { return std::fabs(std::remainder(a - b, 360.0f)); }

float distance_between(Spot a, Spot b) { return std::hypot((float)(a.x - b.x), (float)(a.z - b.z)); }

Spot base_center() { return {g_base_x, g_base_y}; }

float surface_y(Spot spot) { return terrain_support_y(*g_world, (float)spot.x, (float)spot.z); }

Spot offset(Spot from, float heading, float distance) {
    return {from.x + (int)std::lround(std::sin(to_radians(heading)) * distance),
            from.z + (int)std::lround(std::cos(to_radians(heading)) * distance)};
}

bool is_ore(Block block) {
    return block == Block::Coal || block == Block::Iron || block == Block::Copper ||
           block == Block::Crystal || block == Block::Metal;
}

bool is_open_ground(Spot center, int radius) {
    const World& world = *g_world;
    if (!world.in_bounds(center.x, center.z)) return false;
    const int level = world.height_at(center.x, center.z);
    for (int z = center.z - radius; z <= center.z + radius; ++z) {
        for (int x = center.x - radius; x <= center.x + radius; ++x) {
            if (!world.in_bounds(x, z)) return false;
            const Block ground = world.get_ground(x, z);
            if (ground == Block::Water || ground == Block::Lava || is_base_structure(ground)) return false;
            if (object_block_at(world, x, z) != Block::Air) return false;
            if (std::abs(world.height_at(x, z) - level) > 2) return false;
        }
    }
    return true;
}

Vec3 eye_behind(Spot stand, float heading) {
    const Spot back = offset(stand, heading, -kEyeBack);
    return {(float)back.x, surface_y(stand) + kEyeUp, (float)back.z};
}

bool can_see(const Vec3& eye, Spot target) {
    const Vec3 end = {(float)target.x, surface_y(target) + 0.4f, (float)target.z};
    const float distance = std::hypot(end.x - eye.x, end.z - eye.z);
    for (float walked = 1.0f; walked < distance - 1.0f; walked += 1.0f) {
        const float t = walked / distance;
        const Spot under = {world_to_tile(eye.x + (end.x - eye.x) * t), world_to_tile(eye.z + (end.z - eye.z) * t)};
        if (!g_world->in_bounds(under.x, under.z)) return false;
        if (surface_y(under) > eye.y + (end.y - eye.y) * t) return false;
    }
    return true;
}

// Quanto do ceu o relevo ocupa: a media, ao longo do enquadramento, da inclinacao ate o ponto mais alto
// em cada direcao. Um macico largo vale muito; um pico fino, quase nada. Construcao no caminho (base,
// distrito de interiores) desclassifica a vista.
float skyline(Spot stand, float heading) {
    const float eye = surface_y(stand) + kEyeUp;
    float sum = 0.0f;
    int directions = 0;
    for (float side = -kFramedHalfAngle; side <= kFramedHalfAngle; side += 4.0f) {
        float steepest = 0.0f;
        for (float distance = 12.0f; distance <= kVisibleRange; distance += 3.0f) {
            const Spot spot = offset(stand, heading + side, distance);
            if (!g_world->in_bounds(spot.x, spot.z) || g_world->stack_height_at(spot.x, spot.z) > 0) return 0.0f;
            steepest = std::max(steepest, (surface_y(spot) - eye) / distance);
        }
        sum += steepest;
        ++directions;
    }
    return sum / (float)directions;
}

std::vector<Spot> thin_out(const std::vector<Spot>& spots, size_t max_count) {
    std::vector<Spot> sample;
    const size_t step = std::max<size_t>(1, spots.size() / max_count);
    for (size_t i = 0; i < spots.size(); i += step) sample.push_back(spots[i]);
    return sample;
}

std::vector<Spot> take_patch(Spot start, Block ground, std::vector<bool>& visited) {
    const World& world = *g_world;
    std::vector<Spot> patch;
    std::vector<Spot> pending = {start};
    visited[(size_t)start.z * (size_t)world.w + (size_t)start.x] = true;
    while (!pending.empty()) {
        const Spot spot = pending.back();
        pending.pop_back();
        patch.push_back(spot);
        for (const Spot next : {Spot{spot.x + 1, spot.z}, Spot{spot.x - 1, spot.z},
                                Spot{spot.x, spot.z + 1}, Spot{spot.x, spot.z - 1}}) {
            if (!world.in_bounds(next.x, next.z) || world.get_ground(next.x, next.z) != ground) continue;
            const size_t index = (size_t)next.z * (size_t)world.w + (size_t)next.x;
            if (visited[index]) continue;
            visited[index] = true;
            pending.push_back(next);
        }
    }
    return patch;
}

bool has_lava_around(Spot center, int radius) {
    for (int z = center.z - radius; z <= center.z + radius; z += 2) {
        for (int x = center.x - radius; x <= center.x + radius; x += 2) {
            if (g_world->in_bounds(x, z) && g_world->get_ground(x, z) == Block::Lava) return true;
        }
    }
    return false;
}

// O tile mais alto de cada quadra do mapa, do mais alto para o mais baixo.
std::vector<Spot> peaks_by_height() {
    constexpr int kCell = 24;
    const World& world = *g_world;
    std::vector<Spot> peaks;
    for (int cell_z = 0; cell_z < world.h; cell_z += kCell) {
        for (int cell_x = 0; cell_x < world.w; cell_x += kCell) {
            Spot top = {cell_x, cell_z};
            for (int z = cell_z; z < std::min(cell_z + kCell, world.h); ++z) {
                for (int x = cell_x; x < std::min(cell_x + kCell, world.w); ++x) {
                    if (world.height_at(x, z) > world.height_at(top.x, top.z)) top = {x, z};
                }
            }
            peaks.push_back(top);
        }
    }
    std::stable_sort(peaks.begin(), peaks.end(), [&](Spot a, Spot b) {
        return world.height_at(a.x, a.z) > world.height_at(b.x, b.z);
    });
    return peaks;
}

}  // namespace

float heading_between(Spot from, Spot to) {
    return std::atan2((float)(to.x - from.x), (float)(to.z - from.z)) * (180.0f / kPi);
}

Viewpoint find_viewpoint(const std::vector<Spot>& subject, const ViewRules& rules) {
    const std::vector<Spot> sample = thin_out(subject, 300);
    long long sum_x = 0, sum_z = 0;
    for (const Spot spot : sample) { sum_x += spot.x; sum_z += spot.z; }
    const Spot center = {(int)(sum_x / (long long)sample.size()), (int)(sum_z / (long long)sample.size())};

    Viewpoint best;
    int best_seen = 0;
    for (float distance = rules.min_distance; distance <= rules.max_distance; distance += 2.0f) {
        for (int i = 0; i < kHeadings; ++i) {
            const float heading = 360.0f * (float)i / (float)kHeadings;
            const Spot stand = offset(center, heading, -distance);
            if (!is_open_ground(stand, rules.clearance)) continue;
            if (rules.stand_on != Block::Air && g_world->get_ground(stand.x, stand.z) != rules.stand_on) continue;

            const Vec3 eye = eye_behind(stand, heading);
            int seen = 0;
            for (const Spot spot : sample) {
                if (distance_between(stand, spot) > kVisibleRange) continue;
                if (angle_difference(heading_between(stand, spot), heading) > kFramedHalfAngle) continue;
                if (can_see(eye, spot)) ++seen;
            }
            if (seen > best_seen) {
                best_seen = seen;
                best = {stand, heading};
            }
        }
    }
    if (best_seen == 0) throw SceneError("nenhum lugar com vista livre para o que a cena mostra");
    return best;
}

std::vector<Spot> nearest_patch(Block ground, size_t min_tiles) {
    const World& world = *g_world;
    std::vector<bool> visited((size_t)world.w * (size_t)world.h, false);
    std::vector<Spot> nearest;
    float nearest_distance = std::numeric_limits<float>::max();
    for (int z = 0; z < world.h; ++z) {
        for (int x = 0; x < world.w; ++x) {
            if (world.get_ground(x, z) != ground || visited[(size_t)z * (size_t)world.w + (size_t)x]) continue;
            std::vector<Spot> patch = take_patch({x, z}, ground, visited);
            if (patch.size() < min_tiles) continue;
            float distance = std::numeric_limits<float>::max();
            for (const Spot spot : patch) distance = std::min(distance, distance_between(spot, base_center()));
            if (distance < nearest_distance) {
                nearest_distance = distance;
                nearest = std::move(patch);
            }
        }
    }
    if (nearest.empty()) {
        throw SceneError(std::string("este mundo nao tem uma area grande de ") + block_name(ground));
    }
    return nearest;
}

Viewpoint find_mountain_view(float wanted_heading, float tolerance) {
    constexpr size_t kPeaksToTry = 2000;   // os 400 mais altos sao todos no meio da serra, sem chao plano
    std::vector<Spot> peaks = peaks_by_height();
    if (peaks.size() > kPeaksToTry) peaks.resize(kPeaksToTry);

    Viewpoint best;
    float best_skyline = 0.0f;
    for (const Spot peak : peaks) {
        if (has_lava_around(peak, 24)) continue;
        for (float distance = 44.0f; distance <= 92.0f; distance += 8.0f) {
            for (int i = 0; i < kHeadings; ++i) {
                const float heading = 360.0f * (float)i / (float)kHeadings;
                if (angle_difference(heading, wanted_heading) > tolerance) continue;
                const Spot stand = offset(peak, heading, -distance);
                if (!is_open_ground(stand, 4) || !can_see(eye_behind(stand, heading), peak)) continue;
                const float height = skyline(stand, heading);
                if (height <= best_skyline || height > 0.34f) continue;   // acima disso a encosta tapa o ceu
                best_skyline = height;
                best = {stand, heading};
            }
        }
    }
    if (best_skyline <= 0.0f) throw SceneError("nenhuma montanha com vista livre");
    return best;
}

Viewpoint find_canyon_view() {
    const World& world = *g_world;
    Viewpoint best;
    float best_score = 0.0f;
    for (int z = 40; z < world.h - 40; z += 12) {
        for (int x = 40; x < world.w - 40; x += 12) {
            const Spot stand = {x, z};
            if (!is_open_ground(stand, 2) || has_lava_around(stand, 40)) continue;
            const float here = surface_y(stand);
            for (int i = 0; i < kHeadings; i += 2) {
                const float heading = 360.0f * (float)i / (float)kHeadings;
                float lowest = here, wall = 0.0f;
                for (float distance = 6.0f; distance <= 90.0f; distance += 4.0f) {
                    const Spot spot = offset(stand, heading, distance);
                    if (!world.in_bounds(spot.x, spot.z)) break;
                    const float y = surface_y(spot);
                    lowest = std::min(lowest, y);
                    wall = std::max(wall, y - lowest);
                }
                // Fundo abaixo dos pes e, do outro lado, uma parede que volta perto da altura de ca'.
                const float score = std::min(here - lowest, wall);
                if (score <= best_score) continue;
                best_score = score;
                best = {stand, heading};
            }
        }
    }
    if (best_score < 12.0f) throw SceneError("este mundo nao tem canion a vista");
    return best;
}

Viewpoint find_crater_view() {
    const World& world = *g_world;
    Viewpoint best;
    float best_depth = 0.0f;
    for (int z = 60; z < world.h - 60; z += 8) {
        for (int x = 60; x < world.w - 60; x += 8) {
            const Spot center = {x, z};
            const Block ground = world.get_ground(x, z);
            if (ground == Block::Water || ground == Block::Lava || has_lava_around(center, 30)) continue;
            const float floor = surface_y(center);
            for (float radius = 14.0f; radius <= 38.0f; radius += 6.0f) {
                float rim = 1e9f, outside = -1e9f;
                for (int i = 0; i < kHeadings; i += 2) {
                    const float heading = 360.0f * (float)i / (float)kHeadings;
                    rim = std::min(rim, surface_y(offset(center, heading, radius)));
                    outside = std::max(outside, surface_y(offset(center, heading, 1.8f * radius)));
                }
                const float depth = std::min(rim - floor, 2.0f * (rim - outside) + 4.0f);
                if (depth <= best_depth) continue;
                for (int i = 0; i < kHeadings; i += 2) {
                    const float heading = 360.0f * (float)i / (float)kHeadings;
                    const Spot stand = offset(center, heading, -radius - 5.0f);
                    if (!is_open_ground(stand, 1)) continue;
                    best_depth = depth;
                    best = {stand, heading};
                    break;
                }
            }
        }
    }
    if (best_depth < 1.0f) throw SceneError("este mundo nao tem cratera a vista");
    return best;
}

std::vector<Spot> richest_ore_outcrop() {
    constexpr int kCell = 6;
    const World& world = *g_world;
    std::vector<Spot> richest;
    int best_score = 0;
    float best_distance = 0.0f;
    for (int cell_z = 0; cell_z + kCell <= world.h; cell_z += kCell) {
        for (int cell_x = 0; cell_x + kCell <= world.w; cell_x += kCell) {
            std::vector<Spot> ores;
            std::vector<Block> kinds;
            for (int z = cell_z; z < cell_z + kCell; ++z) {
                for (int x = cell_x; x < cell_x + kCell; ++x) {
                    const Block block = object_block_at(world, x, z);
                    if (!is_ore(block)) continue;
                    ores.push_back({x, z});
                    if (std::find(kinds.begin(), kinds.end(), block) == kinds.end()) kinds.push_back(block);
                }
            }
            const int score = (int)kinds.size() * 100 + std::min((int)ores.size(), 16);
            const float distance = distance_between({cell_x, cell_z}, base_center());
            if (kinds.empty() || score < best_score || (score == best_score && distance >= best_distance)) continue;
            best_score = score;
            best_distance = distance;
            richest = std::move(ores);
        }
    }
    if (richest.empty()) throw SceneError("este mundo nao tem minerio a vista");
    return richest;
}

Spot nearest_open_ground(Spot from, int radius) {
    constexpr int kMaxSearch = 200;
    for (int ring = 0; ring <= kMaxSearch; ++ring) {
        for (int dz = -ring; dz <= ring; ++dz) {
            for (int dx = -ring; dx <= ring; ++dx) {
                if (std::max(std::abs(dx), std::abs(dz)) != ring) continue;
                const Spot spot = {from.x + dx, from.z + dz};
                if (is_open_ground(spot, radius)) return spot;
            }
        }
    }
    throw SceneError("nenhum chao plano e livre por perto");
}
