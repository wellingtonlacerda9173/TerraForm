// Coracao de fogo: calor no traje perto da cratera, o nucleo e a erupcao que ele segurava.

#include "campaign/campaign_act3.h"

#include "audio.h"
#include "camera.h"
#include "campaign/death.h"
#include "creatures.h"
#include "game_state.h"
#include "math_core.h"
#include "player_physics.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "ui/hud.h"
#include "vehicle/rover.h"
#include "weather.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern int g_base_x, g_base_y;
extern bool g_surface_dirty;

namespace campaign {
namespace {

constexpr float kHeatSeconds = 55.0f, kCoolSeconds = 16.0f;     // na borda, ate' o traje ferver; longe, ate' esfriar
constexpr float kHeatFade = 40.0f;                              // metros da borda ate' o ar normal
constexpr float kBurnPerSecond = 6.0f;
constexpr float kBombsFrom = 4.0f, kBombsTo = 82.0f, kBombEvery = 1.7f, kBombReach = 240.0f;
constexpr float kLavaStep = 6.0f;
constexpr int kLavaSteps = 4;

struct Crater { bool known = false, found = false; float x = 0.0f, z = 0.0f; };
Crater s_crater;
SESSION_STATE(s_crater);
std::vector<Bomb> s_bombs;
SESSION_STATE(s_bombs);

float away(float x, float z) { return std::hypot(x - g_player.pos.x, z - g_player.pos.y); }

// O ponto com mais lava em volta: a caldeira, nao um dos rios que descem dela.
void find_crater() {
    s_crater = {true, false, 0.0f, 0.0f};
    const SitePos rim = site(Site::Volcano);
    if (!rim.valid()) return;
    constexpr int kReach = 480, kCell = 4, kSide = 2 * kReach / kCell + 1, kWindow = 5;
    std::vector<uint8_t> lava((size_t)kSide * kSide, 0);
    for (int z = 0; z < kSide; ++z)
        for (int x = 0; x < kSide; ++x) lava[(size_t)z * kSide + x] = g_world->get_ground(rim.x - kReach + x * kCell, rim.z - kReach + z * kCell) == Block::Lava;
    int best = 12;                         // menos que isso e' um fio de lava
    for (int z = kWindow; z < kSide - kWindow; ++z)
        for (int x = kWindow; x < kSide - kWindow; ++x) {
            if (!lava[(size_t)z * kSide + x]) continue;
            int count = 0;
            for (int dz = -kWindow; dz <= kWindow; ++dz)
                for (int dx = -kWindow; dx <= kWindow; ++dx) count += dx * dx + dz * dz <= kWindow * kWindow && lava[(size_t)(z + dz) * kSide + x + dx];
            if (count <= best) continue;
            best = count;
            s_crater = {true, true, (float)(rim.x - kReach + x * kCell), (float)(rim.z - kReach + z * kCell)};
        }
}

void update_heat(float dt) {
    const float hot = crater_heat();
    const float shield = has(kThermalSuit) ? 0.25f : rover::driving() ? 0.5f : 1.0f;
    g_run.heat = std::clamp(g_run.heat + (hot * shield / kHeatSeconds - (1.0f - hot) / kCoolSeconds) * dt, 0.0f, 1.0f);
    const int level = g_run.heat >= 1.0f ? 2 : g_run.heat >= 0.6f ? 1 : 0;
    if (level > g_run.heat_warned)
        ui::avisar(level == 2 ? "Traje superaquecido. Afaste-se da cratera." : "O traje está esquentando. Afaste-se para esfriar.",
                   level == 2 ? ui::TipoAviso::Critico : ui::TipoAviso::Aviso);
    if (level > g_run.heat_warned || g_run.heat < 0.4f) g_run.heat_warned = level;
    if (g_run.heat < 1.0f || g_player.hp <= 0) {
        g_run.burn = 0.0f;
        return;
    }
    g_run.burn += kBurnPerSecond * difficulty().damage * dt;
    const int whole = (int)g_run.burn;
    g_run.burn -= (float)whole;
    g_player.hp = std::max(0, g_player.hp - whole);
    if (g_player.hp == 0) player_died(DeathCause::Heat);
}

// O lago de lava incha uns degraus, sempre dentro do poco: a borda onde se anda continua seca.
void raise_lava() {
    float cx = 0.0f, cz = 0.0f;
    if (!crater_center(cx, cz)) return;
    World& world = *g_world;
    constexpr int kReach = 36;
    std::vector<std::pair<int, int>> pool;
    int level = -1;
    for (int dz = -8; dz <= 8 && level < 0; ++dz)
        for (int dx = -8; dx <= 8 && level < 0; ++dx)
            if (world.get_ground((int)cx + dx, (int)cz + dz) == Block::Lava) level = world.height_at((int)cx + dx, (int)cz + dz);
    if (level < 0 || level + 1 > world.height_at(site(Site::Volcano).x, site(Site::Volcano).z) - 10) return;
    const auto molten = [&](int x, int z) { return world.get_ground(x, z) == Block::Lava && std::abs(world.height_at(x, z) - level) <= 1; };
    for (int dz = -kReach; dz <= kReach; ++dz)
        for (int dx = -kReach; dx <= kReach; ++dx) {
            const int x = (int)cx + dx, z = (int)cz + dz;
            if (dx * dx + dz * dz > kReach * kReach || !world.in_bounds(x, z)) continue;
            const bool shore = world.height_at(x, z) <= level && (molten(x + 1, z) || molten(x - 1, z) || molten(x, z + 1) || molten(x, z - 1));
            if (molten(x, z) || shore) pool.push_back({x, z});
        }
    for (const auto& [x, z] : pool) {
        world.set_height(x, z, (int16_t)(level + 1));
        world.set_ground(x, z, Block::Lava);
    }
    g_surface_dirty = true;
}

void throw_bomb() {
    float cx = 0.0f, cz = 0.0f;
    if (!crater_center(cx, cz) || away(cx, cz) > kBombReach) return;
    // Cai em volta de onde ele vai estar; a marca no chao da' dois segundos e meio para desviar.
    const float a = rng_next_f01() * 2.0f * kPi, r = 2.0f + 12.0f * rng_next_f01();
    const float x = g_player.pos.x + g_player.vel.x * 0.8f * kBombFlight + r * std::cos(a), z = g_player.pos.y + g_player.vel.y * 0.8f * kBombFlight + r * std::sin(a);
    if (!g_world->in_bounds(world_to_tile(x), world_to_tile(z))) return;
    s_bombs.push_back({x, z, cx, terrain_surface_y(*g_world, cx, cz) + 2.0f, cz, 0.0f});
}

void land(const Bomb& bomb) {
    const float d = away(bomb.x, bomb.z), near_by = std::clamp(1.0f - d / 40.0f, 0.0f, 1.0f);
    {
        const SoundFrom here(bomb.x, bomb.z);
        play_creature_stomp_sound(0.8f, near_by);
    }
    camera_shake_add(0.25f * near_by);
    if (d > kBombRadius || g_player.hp <= 0 || g_player.pos_y > terrain_surface_y(*g_world, bomb.x, bomb.z) + 2.5f) return;
    if (rover::driving()) {
        rover::damage(8.0f);
        return;
    }
    g_player.hp = std::max(0, g_player.hp - scaled_damage(14));
    if (g_player.hp == 0) player_died(DeathCause::Bomb);
}

void update_bombs(float dt) {
    for (Bomb& bomb : s_bombs) {
        const bool flying = bomb.time < kBombFlight;
        bomb.time += dt;
        if (flying && bomb.time >= kBombFlight) land(bomb);
    }
    s_bombs.erase(std::remove_if(s_bombs.begin(), s_bombs.end(), [](const Bomb& b) { return b.time > kBombFlight + kBombGlow; }), s_bombs.end());
}

void update_eruption(float dt) {
    if (g_progress.eruption <= 0.0f || g_progress.eruption >= kEruptionSeconds) return;
    const float before = g_progress.eruption, now = before + dt;
    g_progress.eruption = now;
    const auto every = [&](float period) { return std::floor(before / period) != std::floor(now / period); };
    const SitePos rim = site(Site::Volcano);
    const float close = std::clamp(1.0f - away((float)rim.x, (float)rim.z) / 700.0f, 0.0f, 1.0f);
    // Antes do tremor, que tambem ronca: vale o primeiro, e o da cratera tem lado.
    const auto roar = [&] {
        sound_from(Site::Volcano, WorldSound::Rumble);
        sound_from(Site::Volcano, WorldSound::Explosion);
    };
    if (before <= 0.02f) {
        weather_request(Weather::Wind, 60.0f);
        roar();
        camera_shake_add(0.9f * close);
    }
    if (every(6.5f) && now < kBombsTo) {
        if (close > 0.3f) roar();
        camera_shake_add(0.45f * close);
    }
    if (every(kLavaStep) && now < kLavaStep * (float)(kLavaSteps + 1)) raise_lava();
    if (every(kBombEvery) && now > kBombsFrom && now < kBombsTo) throw_bomb();
}

}  // namespace

void forget_crater() {
    s_crater = {};
    s_bombs.clear();
}

bool crater_center(float& x, float& z) {
    if (!s_crater.known) find_crater();
    x = s_crater.x;
    z = s_crater.z;
    return s_crater.found;
}

const std::vector<Bomb>& lava_bombs() { return s_bombs; }

// O lugar gravado pode estar a mais de cem metros da lava. Sobe para o ponto mais perto dela em que se chega a pe',
// firme, seco e bem acima do nivel do lago.
SitePos place_on_rim(SitePos old) {
    float cx = 0.0f, cz = 0.0f;
    if (!old.valid() || !crater_center(cx, cz)) return old;
    const World& world = *g_world;
    const WalkField walk = walk_from(world, g_base_x, g_base_y + 34);
    const int lava = world.height_at((int)cx, (int)cz);
    const auto fits = [&](int x, int z) {
        for (int dz = -9; dz <= 9; ++dz)
            for (int dx = -9; dx <= 9; ++dx) {
                if (world.get_ground(x + dx, z + dz) == Block::Lava) return false;
                if (std::max(std::abs(dx), std::abs(dz)) <= 2 && (walk.at(x + dx, z + dz) == WalkField::kFar || std::abs(world.height_at(x + dx, z + dz) - world.height_at(x, z)) > 6)) return false;
            }
        return true;
    };
    SitePos best = old;
    float nearest = std::hypot(old.x - cx, old.z - cz);
    for (int dz = -170; dz <= 170; ++dz)
        for (int dx = -170; dx <= 170; ++dx) {
            const int x = (int)cx + dx, z = (int)cz + dz;
            const float d = std::hypot((float)dx, (float)dz);
            if (d >= nearest || d < 30.0f || !world.in_bounds(x, z) || walk.at(x, z) == WalkField::kFar || world.height_at(x, z) < lava + 12 || !fits(x, z)) continue;
            nearest = d;
            best = {(int16_t)x, (int16_t)z};
        }
    return best;
}

float crater_heat() {
    const SitePos rim = site(Site::Volcano);
    if (!rim.valid() || !has(kAct3Ready) || g_progress.mission < kFireMission) return 0.0f;
    if (away((float)rim.x, (float)rim.z) > 250.0f) return 0.0f;      // longe: nem procura a cratera
    float x = (float)rim.x, z = (float)rim.z;
    crater_center(x, z);
    if (!s_crater.found) { x = (float)rim.x; z = (float)rim.z; }
    const float edge = std::hypot(rim.x - x, rim.z - z) + 4.0f;
    return 1.0f - smoothstep01(edge, edge + kHeatFade, away(x, z));
}

void take_core() {
    g_progress.flags |= kHasCore;
    g_progress.eruption = 0.01f;
}

float lava_shield() { return has(kThermalSuit) ? 0.35f : 1.0f; }

void update_volcano(float dt) {
    update_heat(dt);
    update_eruption(dt);
    update_bombs(dt);
}

}  // namespace campaign
