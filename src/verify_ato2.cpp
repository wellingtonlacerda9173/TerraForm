#include "verify_ato2.h"

#include "camera.h"
#include "campaign/campaign_state.h"
#include "campaign/colony.h"
#include "config_types.h"
#include "campaign/helena.h"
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
#include "weather.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern float g_day_time, g_atmosphere, g_co2_level;
extern int g_base_x, g_base_y;
extern MiniMapRuntime g_minimap;

namespace {

using namespace campaign;

constexpr int kVoice = 4, kVesper = 5, kBreathe = 6, kSand = 7;

// Partida na etapa, com o que o jogador ja' teria, na hora do dia e sem fala na fila.
void act_two(int mission, int step, float day, uint32_t flags = 0) {
    start_new_game();
    g_run.saves = false;
    g_player.hp = 100;
    for (const Block b : {Block::SolarPanel, Block::WaterExtractor, Block::OxygenGenerator}) colony::note_built(b);
    for (int i = 0; i < 3; ++i) apply(Effect::LightPost, (Site)((int)Site::Post1 + i));
    apply(Effect::PistolMk2, Site::Supplies);
    if (mission > kVoice) g_progress.flags |= kAntennaAligned | kRegionRevealed;
    if (mission > kVesper) g_progress.flags |= kHelenaMet | kHelenaHome;
    if (mission > kBreathe) {
        g_progress.flags |= kChargesBlown;
        g_progress.burst = kBurstSeconds;
        g_atmosphere = 47.0f;
        g_co2_level = 16.0f;
    }
    g_progress.flags |= flags;
    jump_to(mission, step);
    g_day_time = day * kDayLength;
    g_selected = Block::Dirt;
    // Ja' na vaga: senao o aviso de "rover pronto" cai em cima da cena.
    const Spot parking = nearest_open_ground({g_base_x + 9, g_base_y + 46}, 3);
    rover::place_at((float)parking.x, (float)parking.z, 0.0f);
    poi_discovery_load(true);               // nem o de "destroco encontrado"
    ui::hud_reiniciar();
}

int step_of(int mission, StepKind kind, int skip = 0) {
    const auto& steps = missions()[(size_t)mission].steps;
    for (int i = 0; i < (int)steps.size(); ++i)
        if (steps[(size_t)i].kind == kind && skip-- == 0) return i;
    throw SceneError("a missao nao tem esta etapa");
}

// O jogador a (right, front) metros do lugar, com a frente do lugar para a base, e a camera voltada para o ponto
// (aim_right, aim_front). `orbit` gira a camera em volta dele.
void view(Site where, float right, float front, float aim_right, float aim_front, float pitch, float distance, float orbit = 0.0f) {
    const SitePos at = site(where);
    const float yaw = std::atan2((float)(g_base_x - at.x), (float)(g_base_y - at.z)), s = std::sin(yaw), c = std::cos(yaw);
    const auto point = [&](float r, float f) {
        return Spot{at.x + (int)std::lround(r * c + f * s), at.z + (int)std::lround(-r * s + f * c)};
    };
    const Spot stand = point(right, front), aim = point(aim_right, aim_front);
    const float heading = heading_between(stand, aim);
    g_player.rotation = g_player.target_rotation = heading;
    teleport_player_to(stand.x, stand.z);
    g_camera.yaw = heading + 180.0f + orbit;
    g_camera.pitch = pitch;
    g_camera.distance = distance;
}

void hold_e() { simulate_key(KEY_E, true); }
bool half_held() { return prompt() && prompt()->progress > 0.55f; }
void hold_pistol() { g_selected = Block::LaserPistol; }
// A camera por cima do ombro, na criatura mais perto; havendo um Alfa, nele.
void face_nearest() {
    const auto away = [](const Creature& c) { return std::hypot(c.x - g_player.pos.x, c.z - g_player.pos.y) - (c.type == EnemyType::Alpha ? 1000.0f : 0.0f); };
    const auto near = std::min_element(g_creatures.begin(), g_creatures.end(), [&](const Creature& a, const Creature& b) { return away(a) < away(b); });
    if (near == g_creatures.end()) return;
    const float heading = std::atan2(near->x - g_player.pos.x, near->z - g_player.pos.y) * (180.0f / kPi);
    g_player.rotation = g_player.target_rotation = heading;
    g_camera.yaw = heading + 180.0f - 12.0f;
}

// ============= 5. Voz no ruido =============

void prepare_peak() { act_two(kVoice, 1, 0.36f); view(Site::Peak, 2.0f, 7.5f, 0.0f, 0.0f, 6.0f, 4.5f, 8.0f); }
void prepare_aligning() { act_two(kVoice, 1, 0.38f); view(Site::Peak, 1.4f, 2.4f, 0.0f, 0.0f, 0.0f, 5.0f, -26.0f); }
void prepare_contact() {
    act_two(kVoice, 2, 0.40f, kAntennaAligned);
    g_run.pause = 1000.0f;
    say({{Voice::Helena, "…alguém na escuta? Aqui é Helena Prado, do Posto Vésper. Por favor, não desligue a antena."}});
    view(Site::Peak, -2.4f, -6.0f, 0.6f, 40.0f, 4.0f, 5.0f, 0.0f);
}
void prepare_region_map() {
    act_two(kVesper, 0, 0.45f);
    g_minimap.world_map_open = true;
    g_minimap.world_zoom = 1.0f;
    g_minimap.world_pan_x = g_player.pos.x;
    g_minimap.world_pan_y = g_player.pos.y;
}

// ============= 6. Posto Vesper =============

void prepare_vesper() { act_two(kVesper, 0, 0.60f); view(Site::Vesper, 9.0f, 17.0f, -0.5f, -3.0f, 9.0f, 6.0f, 6.0f); }
void prepare_vesper_door() { act_two(kVesper, step_of(kVesper, StepKind::Choose), 0.675f, kHelenaMet); view(Site::Vesper, 2.4f, 4.2f, 0.0f, 0.0f, 8.0f, 4.0f, -22.0f); }
void prepare_siege() {
    act_two(kVesper, step_of(kVesper, StepKind::Defend), 0.665f);
    view(Site::Vesper, 1.0f, 8.0f, 6.0f, 40.0f, 14.0f, 6.0f);
    hold_pistol();
    g_run.pause = 0.2f;
}
bool creatures_near() {
    return std::count_if(g_creatures.begin(), g_creatures.end(), [](const Creature& c) { return std::hypot(c.x - g_player.pos.x, c.z - g_player.pos.y) < 8.0f; }) >= 2;
}
void prepare_bench() {
    act_two(kVesper, step_of(kVesper, StepKind::Choose), 0.675f, kHelenaMet);
    g_progress.choices |= 1u << (kVesper * 2);
    jump_to(kVesper, step_of(kVesper, StepKind::Interact));
    ui::hud_reiniciar();
    g_day_time = 0.675f * kDayLength;
    view(Site::VesperLab, 0.9f, 2.0f, 0.0f, 0.0f, 14.0f, 3.2f, -24.0f);
}
void ride_with_helena(float orbit) {
    act_two(kVesper, step_of(kVesper, StepKind::Choose), 0.62f, kHelenaMet);
    g_progress.choices |= 2u << (kVesper * 2);
    jump_to(kVesper, step_of(kVesper, StepKind::Drive, 1));
    ui::hud_reiniciar();
    g_day_time = 0.60f * kDayLength;
    const SitePos post = site(Site::Vesper);
    // Perto da porta: ela so' embarca a poucos passos do rover.
    const float dx = (float)(g_base_x - post.x), dz = (float)(g_base_y - post.z), length = std::hypot(dx, dz);
    const Spot at{post.x + (int)std::lround(dx / length * 10.0f), post.z + (int)std::lround(dz / length * 10.0f)};
    const float heading = heading_between(at, {g_base_x, g_base_y});
    rover::place_at((float)at.x, (float)at.z, heading);
    teleport_player_to(at.x + 2, at.z);
    if (!rover::enter()) throw SceneError("o rover nao apareceu");
    g_camera.yaw = heading + orbit;
    g_camera.pitch = 9.0f;
    g_camera.distance = 5.0f;
}
void prepare_ride() { ride_with_helena(28.0f); }
void orbit_ride() { g_camera.yaw = rover::heading() + 28.0f; g_camera.pitch = 9.0f; }
void prepare_on_foot() {
    act_two(kVesper, step_of(kVesper, StepKind::Choose), 0.62f, kHelenaMet);
    g_progress.choices |= 2u << (kVesper * 2);
    jump_to(kVesper, step_of(kVesper, StepKind::Drive, 1));
    ui::hud_reiniciar();
    g_day_time = 0.60f * kDayLength;
    view(Site::Vesper, 0.5f, 5.0f, 0.5f, 60.0f, 10.0f, 6.0f);
}
void walk_away() {
    simulate_key(KEY_W, true);
    simulate_key(KEY_D, true);              // de lado para a camera, senao ela tapa o jogador
    simulate_key(KEY_LEFT_SHIFT, false);
}
void prepare_home() {
    act_two(kBreathe, 0, 0.40f);
    const Spot stand{g_base_x + 3, g_base_y + 47};
    const float heading = heading_between(stand, {g_base_x - 1, g_base_y + 42});
    g_player.rotation = g_player.target_rotation = heading;
    teleport_player_to(stand.x, stand.z);
    g_camera.yaw = heading + 180.0f - 18.0f;
    g_camera.pitch = 9.0f;
    g_camera.distance = 4.0f;
}

// ============= 7. Respirar fundo =============

void prepare_charge() { act_two(kBreathe, 0, 0.42f); view(Site::Fissure1, 1.2f, 2.4f, 0.0f, 0.0f, 14.0f, 4.0f, -24.0f); }
void place_charge() { hold_e(); }
bool charge_placed() { return site_used(Site::Fissure1); }
// O rover parado ao lado da fenda, com o jogador dentro.
void prepare_at_wheel() {
    act_two(kBreathe, 0, 0.42f);
    const SitePos at = site(Site::Fissure1);
    const float yaw = std::atan2((float)(g_base_x - at.x), (float)(g_base_y - at.z));
    rover::place_at((float)at.x + 2.0f * std::sin(yaw), (float)at.z + 2.0f * std::cos(yaw), yaw * (180.0f / kPi) + 90.0f);
    if (!rover::enter()) throw SceneError("o rover nao abriu a porta");
}
void prepare_detonator() { act_two(kBreathe, step_of(kBreathe, StepKind::Interact, 1), 0.45f); view(Site::Panel, -0.4f, -2.2f, -0.8f, 0.0f, 12.0f, 3.6f, 30.0f); }

// Da eclusa, olhando para a fenda do meio, `t` segundos depois da detonacao.
void after_blast(float t, float air) {
    act_two(kBreathe, step_of(kBreathe, StepKind::Build), 0.47f, kChargesBlown);
    g_progress.burst = t;
    g_atmosphere = air;
    g_run.saves = false;
    const SitePos middle = site(Site::Fissure2), panel = site(Site::Panel);
    const float dx = (float)(middle.x - g_base_x), dz = (float)(middle.z - g_base_y), length = std::hypot(dx, dz);
    // Do lado da base que da' para as fendas, sem a cupula na frente.
    Spot stand = nearest_open_ground({g_base_x + (int)std::lround(dx / length * 62.0f), g_base_y + (int)std::lround(dz / length * 62.0f)}, 2);
    if (dz > 0.0f && std::fabs(dx) < dz) stand = {panel.x + 3, panel.z + 6};
    const float heading = heading_between(stand, {middle.x, middle.z});
    g_player.rotation = g_player.target_rotation = heading;
    teleport_player_to(stand.x, stand.z);
    g_camera.yaw = heading + 180.0f;
    g_camera.pitch = 2.0f;
    g_camera.distance = 5.0f;
}
void prepare_blast() { after_blast(1.0f, 5.0f); }
void prepare_columns() { after_blast(13.0f, 12.0f); }
void prepare_new_sky() { after_blast(62.0f, 46.0f); }
bool second_blast() { return g_progress.burst > 4.6f; }
void prepare_fumarole() { act_two(kBreathe, step_of(kBreathe, StepKind::Build), 0.47f, kChargesBlown); g_progress.burst = kBurstSeconds; g_atmosphere = 47.0f; view(Site::Fissure2, 3.0f, 8.0f, -2.6f, -2.6f, 4.0f, 5.0f, -14.0f); }

// ============= 8. Sob a areia =============

void bring_storm() {
    weather_request(Weather::DustStorm, 900.0f);
    for (int i = 0; i < 60 * 45; ++i) weather_update(1.0f / 60.0f);
}
void prepare_storm() {
    act_two(kSand, 0, 0.50f);
    view(Site::Ruins, 6.0f, 70.0f, 0.0f, 0.0f, 10.0f, 5.0f);
    bring_storm();
}
void press_scanner() { simulate_key(KEY_T, g_run.scan_left <= 0.0f && std::fmod(game_time(), 0.5) < 0.1); }
bool scanned() { return g_run.scan_left > 0.0f && g_run.scan_left < 24.0f; }
void prepare_ruins() {
    act_two(kSand, 1, 0.52f, kRuinsFound);
    view(Site::Ruins, 1.5f, 21.0f, 0.0f, 0.0f, 7.0f, 6.0f, 4.0f);
    bring_storm();
}
void prepare_mural() {
    act_two(kSand, 1, 0.52f, kRuinsFound);
    view(Site::Ruins, 2.6f, -2.2f, 0.0f, -7.5f, 5.0f, 3.6f, 8.0f);
    bring_storm();
}
void prepare_obelisk() {
    act_two(kSand, 1, 0.52f, kRuinsFound);
    g_progress.used |= 1u << (int)next_obelisk();
    g_progress.count = 1;
    const SitePos at = site(next_obelisk()), ruins = site(Site::Ruins);
    const float dx = (float)(ruins.x - at.x), dz = (float)(ruins.z - at.z), length = std::hypot(dx, dz);
    const Spot stand{at.x + (int)std::lround(dx / length * 2.6f), at.z + (int)std::lround(dz / length * 2.6f)};
    const float heading = heading_between(stand, {at.x, at.z});
    g_player.rotation = g_player.target_rotation = heading;
    teleport_player_to(stand.x, stand.z);
    g_camera.yaw = heading + 180.0f + 28.0f;
    g_camera.pitch = 4.0f;
    g_camera.distance = 5.0f;
    bring_storm();
}
void prepare_ruins_clear() {
    act_two(kSand, step_of(kSand, StepKind::Interact, 1), 0.60f, kRuinsFound | kRuinsOpen);
    view(Site::Ruins, -9.0f, 13.0f, 0.0f, -1.0f, 16.0f, 7.0f);
}
void prepare_guard() {
    act_two(kSand, step_of(kSand, StepKind::Boss), 0.58f, kRuinsFound | kRuinsOpen);
    view(Site::Ruins, 0.0f, 5.0f, 0.0f, 30.0f, 12.0f, 6.0f);
    hold_pistol();
}
bool guard_near() {
    return std::any_of(g_creatures.begin(), g_creatures.end(), [](const Creature& c) { return c.type == EnemyType::Alpha && std::hypot(c.x - g_player.pos.x, c.z - g_player.pos.y) < 9.0f; });
}
void prepare_seed() {
    act_two(kSand, step_of(kSand, StepKind::Interact, 1), 0.60f, kRuinsFound | kRuinsOpen);
    view(Site::Ruins, 1.4f, 4.0f, 0.0f, 0.0f, 10.0f, 3.4f, -26.0f);     // antes do aviso da tecla, que cobriria a Semente
}

}  // namespace

void add_act_two_scenes(std::vector<VerifyScene>& scenes) {
    const VerifyScene added[] = {
        {"a2_pico",            "a antena retransmissora no pico, ainda torta, luz vermelha",       prepare_peak},
        {"a2_alinhar",         "o prato girando enquanto o jogador segura E",                      prepare_aligning, hold_e, half_held, 30},
        {"a2_contato",         "a vista do pico, a antena alinhada e a fala de Helena",            prepare_contact, nullptr, nullptr, 150},
        {"a2_mapa",            "o mapa com o posto, as fendas, o lago e o vulcao revelados",       prepare_region_map},
        {"a2_vesper",          "o Posto Vesper ao entardecer, janelas acesas",                     prepare_vesper},
        {"a2_cerco",           "o cerco ao posto",                                                 prepare_siege, face_nearest, creatures_near},
        {"a2_escolha",         "Helena na porta do posto e a escolha na tela",                     prepare_vesper_door},
        {"a2_dados",           "a bancada com os dados, ao lado do posto",                         prepare_bench, hold_e, half_held, 30},
        {"a2_carona",          "Helena no banco do passageiro do rover",                           prepare_ride, orbit_ride, nullptr, 90},
        {"a2_a_pe",            "Helena acompanhando a pe'",                                         prepare_on_foot, walk_away, nullptr, 200},
        {"a2_helena_base",     "Helena vivendo na base",                                           prepare_home, nullptr, nullptr, 150},
        {"a2_carga",           "carga instalada na fenda",                                         prepare_charge, place_charge, charge_placed, 30},
        {"a2_volante",         "ao volante na fenda: a dica manda sair do rover",                  prepare_at_wheel, nullptr, nullptr, 90},
        {"a2_detonador",       "o disparador ao lado do painel da eclusa",                         prepare_detonator, hold_e, half_held, 30},
        {"a2_explosao",        "a segunda explosao, vista da base",                                prepare_blast, nullptr, second_blast, 30},
        {"a2_colunas",         "as tres colunas subindo, vistas da base",                          prepare_columns},
        {"a2_ceu_novo",        "o mesmo lugar um minuto depois: outro ceu, colunas se desfazendo",  prepare_new_sky},
        {"a2_fumarola",        "a fenda aberta soltando vapor",                                    prepare_fumarole},
        {"a2_tempestade",      "dentro da tempestade, o scanner acaba de apontar o sinal",         prepare_storm, press_scanner, scanned},
        {"a2_ruinas",          "a entrada das ruinas na tempestade",                               prepare_ruins},
        {"a2_mural",           "a parede com a ordem dos simbolos",                                prepare_mural},
        {"a2_obelisco",        "segundo obelisco da ordem sendo ativado",                          prepare_obelisk, hold_e, half_held, 30},
        {"a2_guarda",          "o Alfa das ruinas, com a barra de chefe",                          prepare_guard, face_nearest, guard_near},
        {"a2_ruinas_abertas",  "as ruinas em dia limpo, obeliscos acesos",                         prepare_ruins_clear},
        {"a2_semente",         "a Semente no altar aberto",                                        prepare_seed, nullptr, nullptr, 150},
    };
    scenes.insert(scenes.end(), std::begin(added), std::end(added));
}
