// Os tres farois: onde ficam com a Sementeira no meio, o que cada um acende e quem vem por causa da luz.

#include "audio.h"
#include "campaign/campaign_act4.h"
#include "creatures.h"
#include "interiors.h"
#include "math_core.h"
#include "player_physics.h"
#include "ui/hud.h"
#include "vegetation.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern int g_base_x, g_base_y;
extern float g_atmosphere, g_co2_level;

namespace campaign {
namespace {

constexpr float kNever = 1e9f;
constexpr float kAirMost = 81.0f, kCo2Most = 60.0f;      // dai' para cima, so' a usina
constexpr float kVisitorsAt = 6.0f, kCloudsAt = 20.0f;
constexpr float kBreathReach = 14.0f;
constexpr float kBeaconLife = 420.0f, kBeaconMend = 1.0f / 20.0f, kMendAfter = 5.0f,kGuardReach = 70.0f, kRetryPause = 6.0f;

float away_from_player(SitePos at) { return std::hypot(at.x - g_player.pos.x, at.z - g_player.pos.y); }

// ============================================================================ o triangulo

struct Spot { int x = 0, z = 0; float cost = kNever; };

// Um chao plano para a arena, a distancia de caminhada da base, com tres pontos em volta dele a 120 graus.
class TriangleFinder {
public:
    TriangleFinder() : m_world(*g_world), m_walk(walk_from(*g_world, g_base_x, g_base_y + 34)) {
        interior_district_center(m_district_x, m_district_z);
    }

    // Do mais exigente ao que der: mundo dificil tem um triangulo torto, nunca nenhum.
    bool run() const {
        for (const float loose : {1.0f, 1.7f, 3.0f})
            for (const Spot& center : centers(loose))
                if (close_around(center, loose)) return true;
        return false;
    }

private:
    static constexpr size_t kMostCenters = 30;

    // Desnivel medio de um disco em relacao a `floor`, em passos de 0,25 m; kNever = agua, gelo, lava, obra ou parede.
    float unevenness(float cx, float cz, int radius, int floor) const {
        const int stride = std::max(1, radius / 7);
        float sum = 0.0f;
        int seen = 0, shut = 0;
        for (int dz = -radius; dz <= radius; dz += stride)
            for (int dx = -radius; dx <= radius; dx += stride) {
                if (dx * dx + dz * dz > radius * radius) continue;
                const int x = world_to_tile(cx) + dx, z = world_to_tile(cz) + dz;
                if (!m_world.in_bounds(x, z)) return kNever;
                const Block ground = m_world.get_ground(x, z);
                if (ground == Block::Water || ground == Block::Ice || ground == Block::Lava) return kNever;
                if (m_world.stack_height_at(x, z) > 0 || is_module(m_world.get(x, z))) return kNever;
                shut += m_walk.at(x, z) == WalkField::kFar;
                sum += (float)std::abs(m_world.height_at(x, z) - floor);
                ++seen;
            }
        return shut * 20 > seen ? kNever : sum / (float)std::max(1, seen);
    }

    bool lava_within(float cx, float cz, int reach) const {
        for (int dz = -reach; dz <= reach; dz += 8)
            for (int dx = -reach; dx <= reach; dx += 8)
                if (const int x = world_to_tile(cx) + dx, z = world_to_tile(cz) + dz; m_world.in_bounds(x, z) && m_world.get_ground(x, z) == Block::Lava) return true;
        return false;
    }

    // Longe dos outros lugares da historia, do distrito dos interiores e do rio que o degelo ja' tenha aberto.
    bool apart(float x, float z, float from_sites, float from_base) const {
        if (std::hypot(x - (float)g_base_x, z - (float)g_base_y) < from_base) return false;
        if (std::hypot(x - (float)m_district_x, z - (float)m_district_z) < 130.0f + 0.5f * from_sites) return false;
        for (int i = 1; i < kSiteCount; ++i) {
            const Site s = (Site)i;
            if (s >= Site::Lighthouse1 && s <= Site::Seeder) continue;
            if (const SitePos at = site(s); at.valid() && std::hypot(x - at.x, z - at.z) < from_sites) return false;
        }
        return std::none_of(g_progress.river.begin(), g_progress.river.end(),
                            [&](const RiverNode& n) { return std::hypot(x - n.x, z - n.z) < 0.5f * from_sites; });
    }

    Spot center_at(int x, int z, float loose) const {
        const uint16_t steps = m_walk.at(x, z);
        if (steps == WalkField::kFar || steps < 420 || (float)steps > 1050.0f * loose) return {};
        const float to_base = std::max(1.0f, std::hypot((float)(g_base_x - x), (float)(g_base_y - z)));
        const float ax = (float)x + (float)(g_base_x - x) / to_base * kArenaFront, az = (float)z + (float)(g_base_y - z) / to_base * kArenaFront;
        if (!apart(ax, az, 130.0f / loose, 330.0f / loose) || lava_within(ax, az, 80)) return {};
        const int floor = m_world.height_at(x, z);
        const float arena = unevenness(ax, az, 34, floor), gate = unevenness((float)x, (float)z, 18, floor);
        if (arena >= 14.0f * loose || gate >= 14.0f * loose) return {};
        return {x, z, 2.0f * arena + gate + std::fabs((float)steps - 620.0f) * 0.01f};
    }

    std::vector<Spot> centers(float loose) const {
        std::vector<Spot> all, best;
        for (int z = 90; z < m_world.h - 90; z += 12)
            for (int x = 90; x < m_world.w - 90; x += 12)
                if (const Spot spot = center_at(x, z, loose); spot.cost < kNever) all.push_back(spot);
        std::sort(all.begin(), all.end(), [](const Spot& a, const Spot& b) { return a.cost < b.cost; });
        for (const Spot& spot : all) {
            if (best.size() >= kMostCenters) break;
            if (std::none_of(best.begin(), best.end(), [&](const Spot& b) { return std::hypot((float)(b.x - spot.x), (float)(b.z - spot.z)) < 50.0f; })) best.push_back(spot);
        }
        return best;
    }

    Spot corner(const Spot& center, float angle, float loose) const {
        Spot best;
        for (float turn = -0.35f; turn < 0.36f; turn += 0.175f)
            for (float away = 180.0f; away <= 320.0f; away += 20.0f) {
                const float x = (float)center.x + away * std::cos(angle + turn), z = (float)center.z + away * std::sin(angle + turn);
                const int tx = world_to_tile(x), tz = world_to_tile(z);
                if (m_walk.at(tx, tz) == WalkField::kFar) continue;
                const float detour = std::fabs((float)m_walk.at(tx, tz) - (float)m_walk.at(center.x, center.z));
                if (detour > 450.0f * loose || !apart(x, z, 45.0f, 250.0f / loose) || lava_within(x, z, 32)) continue;
                const float rough = unevenness(x, z, 7, m_world.height_at(tx, tz));
                if (rough > 5.0f * loose) continue;
                if (const float cost = rough + detour * 0.005f; cost < best.cost) best = {tx, tz, cost};
            }
        return best;
    }

    bool close_around(const Spot& center, float loose) const {
        std::array<Spot, kBeacons> chosen{};
        float best = kNever;
        for (int turn = 0; turn < 12; ++turn) {
            std::array<Spot, kBeacons> corners{};
            float cost = 0.0f;
            for (int k = 0; k < kBeacons; ++k) {
                corners[(size_t)k] = corner(center, (float)turn * kPi / 18.0f + (float)k * 2.0f * kPi / 3.0f, loose);
                cost += corners[(size_t)k].cost;
            }
            if (cost >= best) continue;
            best = cost;
            chosen = corners;
        }
        if (best >= kNever) return false;
        g_progress.sites[(size_t)Site::Seeder] = {(int16_t)center.x, (int16_t)center.z};
        for (int k = 0; k < kBeacons; ++k) g_progress.sites[(size_t)beacon_site(k)] = {(int16_t)chosen[(size_t)k].x, (int16_t)chosen[(size_t)k].z};
        return true;
    }

    const World& m_world;
    WalkField m_walk;
    int m_district_x = 0, m_district_z = 0;
};

// ============================================================================ a luz atrai

// Um grupo curto, vindo de fora do triangulo. O ultimo farol nao passa por aqui: ele tem a etapa de defesa.
void send_visitors(int index) {
    const SitePos at = site(beacon_site(index)), gate = site(Site::Seeder);
    const float length = std::max(1.0f, std::hypot((float)(at.x - gate.x), (float)(at.z - gate.z)));
    const float x = (float)at.x + 30.0f * (float)(at.x - gate.x) / length, z = (float)at.z + 30.0f * (float)(at.z - gate.z) / length;
    const int group = creatures_new_group(), more = difficulty().squad;
    const bool first = beacons_lit() < 2;
    creatures_add_to_group(group, EnemyType::Crawler, (first ? 3 : 2) + more, x, z, 10.0f, true);
    if (!first) creatures_add_to_group(group, EnemyType::Stalker, 2, x, z, 10.0f, true);
    for (Creature& c : g_creatures) c.mission = c.mission || c.group == group;
    const SoundFrom here(x, z);
    play_creature_howl_sound(1.0f);
}

bool arming() {
    const Step* step = current_step();
    return story() && g_progress.mission == kBeaconMission && step && step->kind == StepKind::Interact;
}

void grow_air(float dt) {
    if (g_atmosphere < kAirMost) g_atmosphere = std::min(kAirMost, g_atmosphere + kAirPerBeacon * dt / kBeaconAirSeconds);
    if (g_co2_level < kCo2Most) g_co2_level = std::min(kCo2Most, g_co2_level + kCo2PerBeacon * dt / kBeaconAirSeconds);
}

void beacon_hit(int damage) {
    g_run.object_life -= (float)scaled_damage(damage) / kBeaconLife;
    g_run.object_rest = 0.0f;
}

}  // namespace

Site beacon_site(int index) { return (Site)((int)Site::Lighthouse1 + index); }
bool beacon_lit(int index) { return g_progress.beacon[(size_t)index] > 0.0f; }
int beacons_lit() { return (int)beacon_lit(0) + (int)beacon_lit(1) + (int)beacon_lit(2); }

Site last_beacon() {
    Site last = Site::Lighthouse1;
    float newest = kNever;
    for (int i = 0; i < kBeacons; ++i)
        if (beacon_lit(i) && g_progress.beacon[(size_t)i] < newest) {
            newest = g_progress.beacon[(size_t)i];
            last = beacon_site(i);
        }
    return last;
}

bool defending_beacon() {
    const Step* step = current_step();
    return step && step->kind == StepKind::Defend && g_progress.mission == kBeaconMission;
}

void place_triangle() {
    TriangleFinder().run();                // sem triangulo nenhum, ficam os lugares de compute_sites()
    level_ground(site(Site::Seeder), 0.0f, 20.0f, 40.0f);
    level_ground(site(Site::Seeder), -kArenaFront, kArenaFlat, 62.0f);
    for (int i = 0; i < kBeacons; ++i) level_ground(site(beacon_site(i)), 0.0f, 4.5f, 14.0f);
}

void light_beacon(Site where) {
    float& lit = g_progress.beacon[(size_t)((int)where - (int)Site::Lighthouse1)];
    lit = std::max(lit, 0.01f);
    sound_from(where, WorldSound::Steam);
    sound_from(where, WorldSound::Build);
}

// A onda vai no farol, como foi na sonda; so' que aqui ele se refaz sozinho e, se apagar, volta so' a onda.
void guard_beacon(float dt) {
    const SitePos at = site(last_beacon());
    if (away_from_player(at) > kGuardReach) creatures_clear_target();
    else creatures_set_target({(float)at.x, (float)at.z, 1.3f, beacon_hit});
    if (g_run.object_life > 0.0f) {
        g_run.object_rest += dt;
        if (g_run.object_rest > kMendAfter) g_run.object_life = std::min(1.0f, g_run.object_life + kBeaconMend * dt);
        return;
    }
    g_run.object_life = 1.0f;
    g_run.spawned = false;
    g_run.pause = kRetryPause;
    g_progress.killed = {};
    creatures_dismiss_mission();
    sound_from((float)at.x, (float)at.z, WorldSound::MetalBreak);
    ui::avisar("O farol quase apagou. A onda recomeça.", ui::TipoAviso::Critico);
    say({{Voice::Lia, "Reacendi o farol daqui. Uma vez eu consigo. Fique entre ele e elas."}});
}

void update_beacons(float dt) {
    for (int i = 0; i < kBeacons; ++i) {
        const SitePos at = site(beacon_site(i));
        vegetation::beacon(i, {(float)at.x, (float)at.z}, beacon_lit(i));
        if (!beacon_lit(i)) continue;
        float& lit = g_progress.beacon[(size_t)i];
        const float before = lit;
        lit = std::min(1e5f, lit + dt);
        const auto crossed = [&](float t) { return before < t && lit >= t; };
        if (lit < kBeaconAirSeconds) grow_air(dt);
        if (away_from_player(at) < kBreathReach && lit > kBeaconOpenSeconds) fill_suit(dt, "O farol enche o seu traje.");
        if (crossed(kBeaconOpenSeconds)) play_music_cue(MusicCue::Beacon);      // o ultimo abre ja' na defesa
        if (!arming()) continue;
        if (crossed(kVisitorsAt)) {
            send_visitors(i);
            if (beacons_lit() == 1) say({{Voice::Lia, "Luz nova, visita nova. Contatos vindo na direção do farol."}});
        }
        if (crossed(kCloudsAt) && beacons_lit() == 1)
            say({{Voice::Lia, "Umidade subindo em volta do farol. Isso aí em cima são nuvens. Conferi duas vezes."}});
    }
}

}  // namespace campaign
