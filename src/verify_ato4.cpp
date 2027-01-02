// Cenas do Ato IV (modo de verificacao).
#include "verify_ato4.h"

#include "camera.h"
#include "campaign/campaign_act3.h"
#include "campaign/campaign_act4.h"
#include "campaign/colony.h"
#include "creatures/internal.h"
#include "game_clock.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "math_core.h"
#include "minimap.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "ui/hud.h"
#include "vegetation.h"
#include "vehicle/rover.h"
#include "verify_places.h"
#include "weather.h"
#include "win32_platform.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern float g_day_time, g_atmosphere, g_co2_level, g_temperature, g_player_oxygen;
extern int g_base_x, g_base_y;

namespace {

using namespace campaign;
using creatures::Act;
using creatures::Attack;

constexpr float kStep = 1.0f / 60.0f;

int step_of(int mission, StepKind kind) {
    const auto& steps = missions()[(size_t)mission].steps;
    for (int i = 0; i < (int)steps.size(); ++i)
        if (steps[(size_t)i].kind == kind) return i;
    throw SceneError("a missao nao tem esta etapa");
}

// Partida na etapa, com o que o Ato III deixa, na hora do dia e sem fala na fila.
void act_four(int mission, int step, float day, int beacons = 0) {
    start_new_game();
    g_run.saves = false;
    g_player.hp = 100;
    g_player_oxygen = 100.0f;
    for (const Block b : {Block::SolarPanel, Block::WaterExtractor, Block::OxygenGenerator, Block::Habitat, Block::CO2Factory}) colony::note_built(b);
    apply(Effect::PistolMk3, Site::None);
    for (int i = 0; i < 3; ++i) apply(Effect::LightPost, (Site)((int)Site::Post1 + i));
    g_progress.flags |= kAntennaAligned | kRegionRevealed | kHelenaMet | kHelenaHome | kChargesBlown | kRuinsFound | kRuinsOpen | kHasSeed | kLakeThawed | kNestsBlown | kHasCore | kThermalSuit;
    g_progress.burst = kBurstSeconds;
    g_progress.thaw = kThawSeconds + 1.0f;
    g_progress.eruption = kEruptionSeconds;
    if (beacons > 0 || mission > kBeaconMission) g_progress.flags |= kBeaconsTaken;
    for (int i = 0; i < beacons; ++i) {
        g_progress.beacon[(size_t)i] = 90.0f - 10.0f * (float)i;
        g_progress.used |= 1u << (int)beacon_site(i);
    }
    g_atmosphere = 47.0f + 7.0f * (float)beacons;
    g_co2_level = 20.0f + 3.0f * (float)beacons;
    const auto lit = g_progress.used;
    jump_to(mission, step);
    g_progress.used = lit;
    g_progress.count = beacons;
    g_day_time = day * kDayLength;
    g_selected = Block::Dirt;
    const Spot parking = nearest_open_ground({g_base_x + 9, g_base_y + 46}, 3);
    rover::place_at((float)parking.x, (float)parking.z, 0.0f);      // na vaga: senao o aviso de "rover pronto" cai na cena
    poi_discovery_load(true);
    ui::hud_reiniciar();
}

// Em (x, z), olhando para (aim_x, aim_z). `orbit` gira a camera em volta do jogador.
void look(Vec2 at, Vec2 aim, float pitch, float distance, float orbit = 0.0f) {
    const float heading = std::atan2(aim.x - at.x, aim.y - at.y) * (180.0f / kPi);
    g_player.rotation = g_player.target_rotation = heading;
    teleport_player_to((int)std::lround(at.x), (int)std::lround(at.y));
    g_camera.yaw = heading + 180.0f + orbit;
    g_camera.pitch = pitch;
    g_camera.distance = distance;
}
void view(Site where, Vec2 from, Vec2 aim, float pitch, float distance, float orbit = 0.0f) {
    look(beside(where, from.x, from.y), beside(where, aim.x, aim.y), pitch, distance, orbit);
}

void hold_e() { simulate_key(KEY_E, true); }
void stay_alive() { g_player.hp = 100; }
bool half_held() { return prompt() && prompt()->progress > 0.55f; }

// ============= 12. Tres farois =============

void prepare_bench() { act_four(kBeaconMission, 0, 0.38f); view(Site::CoreStand, {1.4f, -3.0f}, {0.0f, 0.0f}, 12.0f, 4.0f, -22.0f); }
void prepare_dark_beacon() { act_four(kBeaconMission, 1, 0.50f); view(Site::Lighthouse1, {2.0f, 9.0f}, {0.0f, 0.0f}, 12.0f, 5.0f, 12.0f); }
void prepare_mounting() { act_four(kBeaconMission, 1, 0.52f); view(Site::Lighthouse1, {1.0f, 2.6f}, {0.0f, 0.0f}, 10.0f, 6.5f, -32.0f); }
void prepare_opening() {
    act_four(kBeaconMission, 1, 0.52f);
    update_beacons(kStep);                  // a vegetacao precisa te-lo visto apagado: farol ja' aceso aparece com o verde pronto
    g_progress.used |= 1u << (int)Site::Lighthouse1;
    light_beacon(Site::Lighthouse1);
    g_progress.beacon[0] = 1.2f;
    view(Site::Lighthouse1, {2.0f, 10.0f}, {0.0f, 0.0f}, 4.0f, 6.0f, 14.0f);
}
bool half_open() { return g_progress.beacon[0] > 2.6f; }
void prepare_beacon_day() { act_four(kBeaconMission, 1, 0.45f, 1); view(Site::Lighthouse1, {4.0f, 24.0f}, {0.0f, 0.0f}, 8.0f, 6.0f, 10.0f); }
void prepare_beacon_night() { act_four(kBeaconMission, 1, 0.92f, 1); view(Site::Lighthouse1, {4.0f, 24.0f}, {0.0f, 0.0f}, 8.0f, 6.0f, 10.0f); }
// Ao lado da Sementeira, para um farol a uns 250 m, com a porta na beira do quadro.
void far_view(float day) {
    act_four(kPlantMission, 0, day, 3);
    const SitePos gate = site(Site::Seeder), at = site(Site::Lighthouse2);
    const float d = std::hypot((float)(at.x - gate.x), (float)(at.z - gate.z)), ux = (at.x - gate.x) / d, uz = (at.z - gate.z) / d;
    look({gate.x - 50.0f * ux - 42.0f * uz, gate.z - 50.0f * uz + 42.0f * ux}, {(float)at.x, (float)at.z}, 2.0f, 6.0f, 8.0f);
}
void prepare_far_night() { far_view(0.94f); }
void prepare_far_day() { far_view(0.45f); }
void prepare_defense() {
    act_four(kBeaconMission, step_of(kBeaconMission, StepKind::Defend), 0.90f, 3);
    g_run.pause = 0.1f;
    g_run.object_life = 0.58f;
    view(Site::Lighthouse3, {5.0f, 12.0f}, {0.0f, 0.0f}, 12.0f, 5.5f, 10.0f);
    g_selected = Block::LaserPistol;
}
bool beacon_attacked() {
    const SitePos at = site(Site::Lighthouse3);
    return std::count_if(g_creatures.begin(), g_creatures.end(), [&](const Creature& c) { return c.mission && std::hypot(c.x - at.x, c.z - at.z) < 4.5f; }) >= 2;
}

// ============= 13. O Guardiao =============

void prepare_gate_far() { act_four(kPlantMission, 0, 0.42f, 3); view(Site::Seeder, {-20.0f, 190.0f}, {0.0f, 0.0f}, 3.0f, 6.0f); }
void prepare_gate() { act_four(kPlantMission, 0, 0.42f, 3); view(Site::Seeder, {6.0f, 66.0f}, {0.0f, 0.0f}, 2.0f, 6.0f, 6.0f); }
void prepare_gate_dark() { act_four(kBeaconMission, 1, 0.48f); view(Site::Seeder, {-7.0f, 32.0f}, {0.0f, 0.0f}, -4.0f, 6.0f, -8.0f); }

template <typename Done>
void fight_until(Done done) {
    for (float t = 0.0f; t < 14.0f && !done(); t += kStep) {
        g_player.hp = 100;
        update_creatures(kStep);
    }
}
Creature* boss_body() {
    for (Creature& c : g_creatures)
        if (c.type == EnemyType::Guardian) return &c;
    throw SceneError("o Guardiao nao nasceu");
}
// Na arena, na fase 2, com o jogador a (right, front) metros do pe' da Sementeira.
void duel(Vec2 from, float pitch, float distance, float orbit) {
    act_four(kPlantMission, step_of(kPlantMission, StepKind::Boss), 0.45f, 3);
    const Vec2 middle = arena_center();
    look(beside(Site::Seeder, from.x, from.y), middle, pitch, distance, orbit);
    if (!boss_spawn(middle.x, middle.y)) throw SceneError("o Guardiao nao coube na arena");
    fight_until([] { return boss_state().stage == BossStage::Fighting; });
    boss_body()->hp = (int)(0.60f * (float)boss_body()->max_hp);
    fight_until([] { return boss_state().phase == 2 && boss_state().stage == BossStage::Fighting; });
    g_selected = Block::LaserPistol;
    ui::hud_reiniciar();
}
void prepare_duel() { duel({5.0f, 54.0f}, 10.0f, 6.5f, 10.0f); }
void prepare_shelter() {
    duel({14.0f, 52.0f}, 12.0f, 6.5f, 48.0f);
}
bool beaming() {
    const Creature* boss = boss_body();
    return boss->attack.act == Act::Beam && boss->attack.stage == Attack::Stage::Hit && boss->attack.time > 1.1f;
}
// O feixe ja' alcancou o jogador, e ha' uma petala no meio.
bool sheltered() {
    const Creature* boss = boss_body();
    Vec3 stone{};
    return beaming() && boss->attack.time > 2.1f &&
           petal_stops({boss->x, boss->y + 5.0f, boss->z}, {g_player.pos.x, g_player.pos_y, g_player.pos.y}, stone);
}
void prepare_chamber() {
    act_four(kPlantMission, step_of(kPlantMission, StepKind::Interact), 0.46f, 3);
    g_run.door = 1.0f;
    view(Site::Seeder, {0.3f, 1.6f}, {0.0f, -3.0f}, 6.0f, 4.6f, 16.0f);
}
void prepare_door_open() {
    act_four(kPlantMission, step_of(kPlantMission, StepKind::Interact), 0.46f, 3);
    g_run.door = 0.35f;
    view(Site::Seeder, {-3.0f, 21.0f}, {0.0f, 0.0f}, 2.0f, 5.0f, -6.0f);
}
// A usina ligada ha' `t` segundos, com o ar e o verde de entao.
void plant_at(float t, float day) {
    act_four(kPlantMission, (int)missions()[kPlantMission].steps.size() - 1, day, 3);
    start_plant();
    while (g_progress.plant < t) update_plant(kStep);
}
void prepare_awakening() { plant_at(7.0f, 0.48f); view(Site::Seeder, {5.0f, 30.0f}, {0.0f, 0.0f}, 0.0f, 6.0f, 8.0f); }
// Do alto da planicie, ja' na missao seguinte: sem o aviso de missao cumprida por cima da vista.
void plant_from_afar(float t) {
    plant_at(t, 0.50f);
    jump_to(kRainMission, 0);
    ui::hud_reiniciar();
    view(Site::Seeder, {-30.0f, 120.0f}, {0.0f, 0.0f}, 6.0f, 6.0f);
}
void prepare_change() { plant_from_afar(32.0f); }
void prepare_green() {
    plant_from_afar(kPlantSeconds);
    vegetation::hold_planet(0.85f);
}

// ============= 14. Primeira chuva =============

// Com as capsulas chamadas e o planeta ja' verde.
void pods_called(int step, float day) {
    act_four(kRainMission, step, day, 3);
    g_progress.flags |= kPlantOn;
    g_progress.plant = kPlantSeconds;
    g_atmosphere = 94.0f;
    g_co2_level = 72.0f;
    g_temperature = 26.0f;
    vegetation::hold_planet(0.85f);
    call_pods();
}
template <typename Done>
void play_until(Done done) {
    for (int i = 0; i < 60 * 120; ++i) {
        if (done()) return;
        game_clock_advance();
        update_game(kStep);
    }
    throw SceneError("o jogo nao chegou ao momento da cena");
}
// Do painel em diante e' o jogo que anda: a chuva, a hora e as capsulas sao as que o jogador ve'.
void prepare_rain() {
    pods_called(step_of(kRainMission, StepKind::Scene) - 1, 0.69f);
    look({(float)g_base_x + 3.0f, (float)g_base_y + 39.0f}, {(float)g_base_x + 30.0f, (float)g_base_y + 80.0f}, 6.0f, 5.0f, 8.0f);
    play_until([] { return g_progress.timer >= 12.0f; });
    ui::hud_reiniciar();
}
void finale_at(StepKind kind, float t) {
    prepare_rain();
    teleport_player_to(g_base_x + 2, g_base_y + 58);
    play_until([&] { return current_step()->kind == kind && g_progress.timer >= t; });
}
void prepare_pods() { finale_at(StepKind::Scene, 25.0f); }
void prepare_first_pods() { finale_at(StepKind::Scene, 8.0f); }
void prepare_final() { finale_at(StepKind::Credits, 4.5f); }
void prepare_credits() { finale_at(StepKind::Credits, 19.5f); }
void prepare_credits_art() { finale_at(StepKind::Credits, 27.0f); }
void prepare_credits_sound() { finale_at(StepKind::Credits, 38.0f); }
void prepare_thanks() { finale_at(StepKind::Credits, 47.0f); }
void morning_after() {
    pods_called(0, 0.40f);
    g_progress.landing = kLandingSeconds;
    g_progress.mission = (int)missions().size();
    leave_story();
    colony::planet_saved();
    weather_reset();
    ui::hud_reiniciar();
}
void prepare_landed() {
    morning_after();
    Pod pod{};
    if (!pod_at(0, pod)) throw SceneError("as capsulas nao pousaram");
    const Spot stand = nearest_open_ground({(int)std::lround(pod.at.x) + 9, (int)std::lround(pod.at.z) + 9}, 2);
    look({(float)stand.x, (float)stand.z}, {pod.at.x, pod.at.z}, 8.0f, 6.0f, 12.0f);
}
void prepare_free_life() {
    morning_after();
    look({(float)g_base_x + 3.0f, (float)g_base_y + 46.0f}, {(float)g_base_x + 60.0f, (float)g_base_y + 130.0f}, 6.0f, 6.0f);
}

}  // namespace

void add_act_four_scenes(std::vector<VerifyScene>& scenes) {
    const VerifyScene added[] = {
        {"a4_bancada",       "os tres farois dobrados e o nucleo na bancada perto da eclusa",   prepare_bench},
        {"a4_farol_apagado", "a sapata de pedra 'a espera do farol, de dia",                    prepare_dark_beacon},
        {"a4_farol_montar",  "o farol sendo montado enquanto o jogador segura a tecla",         prepare_mounting, hold_e, half_held, 30},
        {"a4_farol_abrindo", "o mastro subindo e as pernas no chao",                            prepare_opening, nullptr, half_open, 5},
        {"a4_farol_dia",     "farol aceso de dia, com verde em volta",                          prepare_beacon_day, nullptr, nullptr, 150},
        {"a4_farol_noite",   "o mesmo farol 'a noite",                                          prepare_beacon_night, nullptr, nullptr, 150},
        {"a4_farois_longe",  "os farois vistos de longe 'a noite, apontando para a Sementeira", prepare_far_night},
        {"a4_farois_dia",    "a mesma vista de dia",                                            prepare_far_day},
        {"a4_defesa",        "criaturas batendo no ultimo farol, com a vida dele na tela",      prepare_defense, stay_alive, beacon_attacked},
        {"a4_porta_longe",   "a entrada da Sementeira vista de longe",                          prepare_gate_far},
        {"a4_porta",         "a entrada e a arena com as petalas, tres farois acesos",          prepare_gate},
        {"a4_porta_dormindo", "a entrada antes dos farois: simbolos apagados",                  prepare_gate_dark},
        {"a4_luta",          "o Guardiao na arena, no feixe",                                   prepare_duel, stay_alive, beaming},
        {"a4_abrigo",        "o feixe parado por uma petala, com o jogador atras",              prepare_shelter, stay_alive, sheltered},
        {"a4_porta_abrindo", "a porta se abrindo depois da luta",                               prepare_door_open, nullptr, nullptr, 20},
        {"a4_coracao",       "a Semente indo para o coracao da usina",                          prepare_chamber, hold_e, half_held, 30},
        {"a4_usina",         "a usina ligando: coluna de luz e o aro no chao",                  prepare_awakening, nullptr, nullptr, 30},
        {"a4_mudanca",       "o planeta mudando: verde correndo, ceu mais claro",               prepare_change, nullptr, nullptr, 30},
        {"a4_verde",         "a mesma vista com o planeta verde",                               prepare_green, nullptr, nullptr, 150},
        {"a4_chuva",         "saindo da base debaixo da primeira chuva",                        prepare_rain, nullptr, nullptr, 120},
        {"a4_primeiras",     "os primeiros grupos de capsulas apontando no ceu",                prepare_first_pods, nullptr, nullptr, 60},
        {"a4_capsulas",      "as 312 luzes descendo, freando, com trilha",                      prepare_pods, nullptr, nullptr, 60},
        {"a4_final",         "tela final: a marca sobre as capsulas",                           prepare_final, nullptr, nullptr, 30},
        {"a4_creditos",      "creditos: bibliotecas",                                           prepare_credits, nullptr, nullptr, 30},
        {"a4_creditos_arte", "creditos: texturas e modelos CC0",                                prepare_credits_art, nullptr, nullptr, 30},
        {"a4_creditos_som",  "creditos: musica e sons CC0",                                     prepare_credits_sound, nullptr, nullptr, 30},
        {"a4_obrigado",    "a ultima pagina, com as capsulas pousadas",                       prepare_thanks, nullptr, nullptr, 30},
        {"a4_pousadas",      "um grupo de capsulas pousadas, visto de perto",                   prepare_landed, nullptr, nullptr, 60},
        {"a4_livre",        "jogo livre no planeta verde, na manha seguinte",                  prepare_free_life, nullptr, nullptr, 150},
    };
    scenes.insert(scenes.end(), std::begin(added), std::end(added));
}
