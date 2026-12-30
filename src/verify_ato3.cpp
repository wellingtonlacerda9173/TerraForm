#include "verify_ato3.h"

#include "camera.h"
#include "campaign/campaign_act3.h"
#include "campaign/colony.h"
#include "config_types.h"
#include "creatures.h"
#include "game_clock.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "math_core.h"
#include "minimap.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "ui/hud.h"
#include "vehicle/rover.h"
#include "verify_places.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern float g_day_time, g_atmosphere, g_co2_level;
extern int g_base_x, g_base_y;

namespace {

using namespace campaign;

constexpr float kStep = 1.0f / 60.0f;

int step_of(int mission, StepKind kind) {
    const auto& steps = missions()[(size_t)mission].steps;
    for (int i = 0; i < (int)steps.size(); ++i)
        if (steps[(size_t)i].kind == kind) return i;
    throw SceneError("a missao nao tem esta etapa");
}

// Partida na etapa, com o que o jogador ja' teria, na hora do dia e sem fala na fila.
void act_three(int mission, int step, float day) {
    start_new_game();
    g_run.saves = false;
    g_player.hp = 100;
    for (const Block b : {Block::SolarPanel, Block::WaterExtractor, Block::OxygenGenerator, Block::Habitat, Block::CO2Factory}) colony::note_built(b);
    apply(Effect::PistolMk2, Site::Supplies);
    g_progress.flags |= kAntennaAligned | kRegionRevealed | kHelenaMet | kHelenaHome | kChargesBlown | kRuinsFound | kRuinsOpen | kHasSeed;
    g_progress.burst = kBurstSeconds;
    g_atmosphere = 47.0f;
    g_co2_level = 16.0f;
    jump_to(mission, step);
    g_day_time = day * kDayLength;
    g_selected = Block::Dirt;
    const Spot parking = nearest_open_ground({g_base_x + 9, g_base_y + 46}, 3);
    rover::place_at((float)parking.x, (float)parking.z, 0.0f);      // na vaga: senao o aviso de "rover pronto" cai na cena
    poi_discovery_load(true);
    ui::hud_reiniciar();
}

// Em (x, z), olhando para (aim_x, aim_z). `orbit` gira a camera em volta do jogador.
void look(float x, float z, float aim_x, float aim_z, float pitch, float distance, float orbit = 0.0f) {
    const float heading = std::atan2(aim_x - x, aim_z - z) * (180.0f / kPi);
    g_player.rotation = g_player.target_rotation = heading;
    teleport_player_to((int)std::lround(x), (int)std::lround(z));
    g_camera.yaw = heading + 180.0f + orbit;
    g_camera.pitch = pitch;
    g_camera.distance = distance;
}

// A (right, front) metros do lugar, com a frente dele para a base.
Vec2 beside(Site where, float right, float front) {
    const SitePos at = site(where);
    const float yaw = std::atan2((float)(g_base_x - at.x), (float)(g_base_y - at.z)), s = std::sin(yaw), c = std::cos(yaw);
    return {at.x + right * c + front * s, at.z - right * s + front * c};
}
void view(Site where, float right, float front, float aim_right, float aim_front, float pitch, float distance, float orbit = 0.0f) {
    const Vec2 stand = beside(where, right, front), aim = beside(where, aim_right, aim_front);
    look(stand.x, stand.y, aim.x, aim.y, pitch, distance, orbit);
}

// A `distance` metros do meio dos ninhos, do lado em que o terreno deixa a camera baixa.
void view_nests(float distance, float pitch, float camera, float orbit = 0.0f) {
    const SitePos at = site(Site::Nest);
    const int floor = g_world->height_at(at.x, at.z);
    float best = 1e9f, best_angle = 0.0f;
    for (int i = 0; i < 32; ++i) {
        const float a = 2.0f * kPi * (float)i / 32.0f;
        float slope = 0.0f;
        for (float r = 6.0f; r <= distance + camera; r += 2.0f) slope = std::max(slope, (float)std::abs(g_world->height_at(at.x + (int)(r * std::cos(a)), at.z + (int)(r * std::sin(a))) - floor));
        if (slope < best) { best = slope; best_angle = a; }
    }
    look(at.x + distance * std::cos(best_angle), at.z + distance * std::sin(best_angle), at.x, at.z, pitch, camera, orbit);
}

void hold_e() { simulate_key(KEY_E, true); }
bool half_held() { return prompt() && prompt()->progress > 0.55f; }

// ============= 9. O grande degelo =============

void protecting(float share) {
    const int step = step_of(kThawMission, StepKind::Protect);
    act_three(kThawMission, step, 0.42f);
    g_progress.timer = share * missions()[kThawMission].steps[(size_t)step].seconds;
    g_run.pause = 1000.0f;
}
void prepare_planting() { act_three(kThawMission, 0, 0.36f); view(Site::FrozenLake, 1.8f, 2.4f, 0.0f, 0.0f, 10.0f, 5.5f, -28.0f); }
void prepare_probe() { protecting(0.12f); view(Site::FrozenLake, 3.6f, 5.4f, 0.0f, 0.0f, 10.0f, 4.5f, 10.0f); }
void prepare_attack() {
    protecting(0.45f);
    g_run.pause = 0.1f;
    g_run.object_life = 0.62f;
    view(Site::FrozenLake, 6.0f, 6.0f, 0.0f, 0.0f, 14.0f, 5.0f, 8.0f);
    g_selected = Block::LaserPistol;
}
bool probe_attacked() {
    const SitePos at = site(Site::FrozenLake);
    return std::count_if(g_creatures.begin(), g_creatures.end(), [&](const Creature& c) { return c.mission && std::hypot(c.x - at.x, c.z - at.z) < 3.2f; }) >= 2;
}
void prepare_cracks() { protecting(0.92f); view(Site::FrozenLake, 2.0f, 11.0f, 0.0f, 0.0f, 26.0f, 7.0f); }

// O degelo no segundo `t`, com o mundo como ele estaria.
void thaw_at(float t, float day = 0.46f) {
    act_three(kThawMission, step_of(kThawMission, StepKind::Escape), day);
    start_thaw();
    while (g_progress.thaw < t) update_thaw(kStep);
}
// Antes de a etapa acabar, senao o letreiro cobre a vista; depois, ja' na missao seguinte.
void prepare_opening() { thaw_at(17.0f); view(Site::FrozenLake, 0.0f, 19.0f, 0.0f, -10.0f, 16.0f, 7.0f); }
void thawed(float t, float day) { thaw_at(t, day); jump_to(kNestMission, 0); ui::hud_reiniciar(); }
void prepare_open_water() { thawed(85.0f, 0.50f); view(Site::FrozenLake, 0.0f, 19.0f, 0.0f, -10.0f, 14.0f, 7.0f); }

// Na margem do rio, no metro `share` do curso, olhando rio abaixo ou acima.
void river_view(float share, float side, int ahead, float pitch, float distance) {
    const std::vector<RiverNode>& river = g_progress.river;
    if (river.size() < 60) throw SceneError("o rio nao nasceu");
    const int i = std::clamp((int)(share * (float)river.size()), 8, (int)river.size() - 9), aim = std::clamp(i + ahead, 0, (int)river.size() - 1);
    const RiverNode &a = river[(size_t)i - 4], &b = river[(size_t)i + 4], &n = river[(size_t)i], &to = river[(size_t)aim];
    const float dx = (float)(b.x - a.x), dz = (float)(b.z - a.z), d = std::max(1.0f, std::hypot(dx, dz));
    look(n.x - dz / d * side, n.z + dx / d * side, to.x, to.z, pitch, distance);
}
void prepare_spring() { thawed(40.0f, 0.46f); river_view(0.10f, 9.0f, 30, 18.0f, 7.0f); }
void prepare_river() { thawed(90.0f, 0.50f); river_view(0.45f, 8.0f, 30, 18.0f, 7.0f); }
void prepare_river_end() { thawed(90.0f, 0.62f); river_view(0.86f, 11.0f, 20, 18.0f, 7.0f); }

// ============= 10. O ninho =============

void prepare_nest() { act_three(kNestMission, 0, 0.52f); view_nests(17.0f, 14.0f, 6.0f, 12.0f); }
void prepare_nest_close() { act_three(kNestMission, 1, 0.70f); const NestSpot n = nest_spot(0); const SitePos c = site(Site::Nest); look(c.x + 0.4f * (n.x - c.x), c.z + 0.4f * (n.z - c.z), n.x, n.z, 8.0f, 3.6f, 24.0f); }
void prepare_charge() { act_three(kNestMission, 1, 0.60f); view(Site::Nest, 1.4f, 2.4f, 0.0f, 0.0f, 12.0f, 4.4f, -24.0f); }
void prepare_fuse() {
    act_three(kNestMission, step_of(kNestMission, StepKind::Escape), 0.60f);
    g_progress.used |= 1u << (int)Site::Nest;
    g_progress.fuse = kFuseSeconds - 7.5f;
    view(Site::Nest, 1.0f, 11.0f, 0.0f, 0.0f, 12.0f, 5.0f);
}
void prepare_blast() {
    act_three(kNestMission, step_of(kNestMission, StepKind::Escape), 0.60f);
    g_progress.fuse = kFuseSeconds - 0.6f;
    view_nests(17.0f, 12.0f, 6.0f, 12.0f);
}
bool blast_open() { return g_progress.fuse > kFuseSeconds + 0.7f; }
void prepare_burnt() {
    act_three(kNestMission, step_of(kNestMission, StepKind::Defend), 0.64f);
    g_progress.flags |= kNestsBlown;
    g_progress.nests = 15;
    g_progress.fuse = kFuseSeconds + kSmokeSeconds;
    g_run.pause = 1000.0f;
    ui::hud_reiniciar();
    view_nests(14.0f, 14.0f, 5.0f, 14.0f);
}

// ============= 11. Coracao de fogo =============

constexpr float kFireDay = 0.63f;          // a hora mais tarde a que esta missao chega

void prepare_core() { act_three(kFireMission, 1, kFireDay); g_run.heat = 0.35f; view(Site::Volcano, 2.4f, 4.6f, 0.0f, 0.0f, 8.0f, 4.6f, -14.0f); }
void prepare_pulling() { act_three(kFireMission, 1, kFireDay); g_run.heat = 0.72f; view(Site::Volcano, 1.2f, 2.3f, 0.0f, 0.0f, 6.0f, 4.2f, -34.0f); }
// `turn` graus para o lado da cratera: na encosta, de frente para ela a camera bateria no morro.
void eruption_at(float t, float away, float turn, float pitch) {
    act_three(kFireMission, step_of(kFireMission, StepKind::Escape), kFireDay);
    g_progress.flags |= kHasCore;
    g_progress.eruption = t;
    float x = 0.0f, z = 0.0f;
    if (!crater_center(x, z)) throw SceneError("mundo sem cratera");
    const SitePos rim = site(Site::Volcano);
    const float dx = rim.x - x, dz = rim.z - z, d = std::max(1.0f, std::hypot(dx, dz));
    const float px = rim.x + dx / d * away, pz = rim.z + dz / d * away, to = std::atan2(-dx, -dz) + turn * kPi / 180.0f;
    look(px, pz, px + 50.0f * std::sin(to), pz + 50.0f * std::cos(to), pitch, 6.0f);
}
void prepare_eruption() { eruption_at(14.0f, 3.0f, 0.0f, 4.0f); }
void prepare_bombs() { eruption_at(20.0f, 60.0f, 150.0f, 24.0f); }
// Dentro do quadro: a frente do jogador e nao muito para o lado.
bool in_front(float x, float z) {
    const float yaw = (g_camera.yaw + 180.0f) * kPi / 180.0f, dx = x - g_player.pos.x, dz = z - g_player.pos.y;
    const float ahead = dx * std::sin(yaw) + dz * std::cos(yaw), side = std::fabs(dx * std::cos(yaw) - dz * std::sin(yaw));
    return ahead > 2.0f && side < 0.7f * ahead + 1.0f;
}
bool bomb_falling() { return std::any_of(lava_bombs().begin(), lava_bombs().end(), [](const Bomb& b) { return b.time > 0.45f * kBombFlight && b.time < 0.95f * kBombFlight && in_front(b.x, b.z); }); }
void prepare_column() {
    act_three(kFireMission, step_of(kFireMission, StepKind::Escape), kFireDay);
    g_progress.flags |= kHasCore;
    g_progress.eruption = 45.0f;
    float x = 0.0f, z = 0.0f;
    if (!crater_center(x, z)) throw SceneError("mundo sem cratera");
    // Quase a salvo: mais longe que isto a etapa acaba e o letreiro cobre a vista.
    const SitePos rim = site(Site::Volcano);
    const float dx = (float)g_base_x - rim.x, dz = (float)g_base_y - rim.z, d = std::hypot(dx, dz);
    look(rim.x + dx / d * 192.0f, rim.z + dz / d * 192.0f, x, z, 2.0f, 6.0f);
}
void prepare_cooked() { act_three(kFireMission, 1, kFireDay); g_run.heat = 1.0f; view(Site::Volcano, 2.4f, 4.6f, 0.0f, 0.0f, 12.0f, 5.0f, 16.0f); }

}  // namespace

void add_act_three_scenes(std::vector<VerifyScene>& scenes) {
    const VerifyScene added[] = {
        {"a3_fincar",       "a sonda sendo montada no gelo enquanto o jogador segura E",       prepare_planting, hold_e, half_held, 30},
        {"a3_sonda",        "a sonda furando o lago, broca acesa",                             prepare_probe, nullptr, nullptr, 90},
        {"a3_ataque",       "criaturas batendo na sonda, com a vida dela no alto da tela",     prepare_attack, nullptr, probe_attacked},
        {"a3_rachaduras",   "o gelo rachado em volta da sonda, no fim da contagem",            prepare_cracks},
        {"a3_degelo",       "o lago se abrindo em placas, visto da margem",                    prepare_opening},
        {"a3_lago_aberto",  "o mesmo lugar um minuto depois: agua e placas boiando",           prepare_open_water},
        {"a3_nascente",     "a agua abrindo caminho para fora do lago",                        prepare_spring},
        {"a3_rio",          "o primeiro rio, no meio do curso",                                prepare_river},
        {"a3_rio_fim",      "a lagoa onde o rio termina",                                      prepare_river_end},
        {"a3_ninho",        "a cratera com os quatro ninhos vivos",                            prepare_nest},
        {"a3_ninho_perto",  "um ninho de perto, ovos acesos",                                  prepare_nest_close},
        {"a3_carga",        "o jogador armando o explosivo entre os ninhos",                   prepare_charge, hold_e, half_held, 30},
        {"a3_contagem",     "a carga armada e a contagem na tela",                             prepare_fuse},
        {"a3_explosao",     "a explosao dos ninhos",                                           prepare_blast, nullptr, blast_open, 5},
        {"a3_ninho_morto",  "os ninhos queimados, depois da fumaca",                           prepare_burnt},
        {"a3_nucleo",       "o nucleo no berco, na borda da cratera, calor subindo",           prepare_core},
        {"a3_retirar",      "o nucleo saindo do berco, traje quente",                          prepare_pulling, hold_e, half_held, 30},
        {"a3_calor",        "traje superaquecido: o aviso na tela",                            prepare_cooked, nullptr, nullptr, 45},
        {"a3_erupcao",      "a erupcao vista da encosta",                                      prepare_eruption},
        {"a3_bombas",       "pedra em brasa caindo e a marca no chao",                         prepare_bombs, nullptr, bomb_falling, 5},
        {"a3_coluna",       "a coluna de cinza vista de longe",                                prepare_column},
    };
    scenes.insert(scenes.end(), std::begin(added), std::end(added));
}
