#include "campaign/campaign_state.h"

#include "audio.h"
#include "campaign/campaign_act3.h"
#include "campaign/campaign_act4.h"
#include "campaign/colony.h"
#include "camera.h"
#include "creatures.h"
#include "game_clock.h"
#include "game_state.h"
#include "interiors.h"
#include "inventory_crafting.h"
#include "lighting.h"
#include "math_core.h"
#include "modules_building.h"
#include "player_physics.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "ui/hud.h"
#include "ui/ui_theme.h"
#include "ui_menu.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern float g_day_time;
extern float g_base_energy, g_base_water, g_base_oxygen, g_base_food, g_base_integrity;
extern float g_player_oxygen, g_player_water, g_player_food, g_oxygen, g_water_res;
extern int g_base_x, g_base_y;
extern GameSettings g_settings;
extern UnlockProgress g_unlocks;

namespace campaign {

Progress g_progress;
Run g_run;
SESSION_STATE(g_progress);
SESSION_STATE(g_run);

namespace {

constexpr float kAutosaveSeconds = 170.0f;   // regra do projeto: a morte custa no maximo 3 minutos
constexpr float kFirstIntro = 1.0f, kBetweenMissions = 9.0f;

bool calm() {
    if (!g_player.on_ground || !act_three_calm()) return false;
    // Passado o prazo, grava como estiver: o save nao guarda criaturas, e after_return() repoe vida, ar, agua e comida.
    if (g_run.since_save > kAutosaveSeconds) return true;
    if (g_player.hp < 35 || g_player_oxygen < 12.0f) return false;
    // Um Rastejador teimoso segue por centenas de metros: com vida de sobra, basta ele nao estar em cima.
    const float reach = g_run.since_save > 45.0f && g_player.hp >= 60 ? 7.0f : 30.0f;
    return std::none_of(g_creatures.begin(), g_creatures.end(), [reach](const Creature& c) {
        return c.state == Creature::State::Chasing && std::hypot(c.x - g_player.pos.x, c.z - g_player.pos.y) < reach;
    });
}

void update_checkpoint(float dt) {
    if (!g_run.saves) return;
    g_run.since_save += dt;
    if (!g_run.save_pending && g_run.since_save < kAutosaveSeconds) return;
    if (!calm()) return;
    const bool announced = g_run.save_pending;
    g_run.save_pending = false;
    g_run.since_save = 0.0f;
    if (!save_checkpoint() || !announced) return;
    ui::avisar("Ponto de controle.");
    play_ui_sound(UiSound::Checkpoint);
}

// Em que ritmo o ceu anda para ficar na faixa da etapa. Dentro dela, devagar; antes, corre ate' ela;
// passou um pouco, espera (o sol nunca volta).
float turn(float v) { return v - std::floor(v); }
float day_phase() { return std::fmod(g_day_time, kDayLength) / kDayLength; }
float sky_seconds(const Sky& sky) { return sky.seconds * (sky.countdown ? difficulty().time : 1.0f); }

float sky_speed(const Sky& sky, float dt) {
    if (sky.from < 0.0f) return 1.0f;
    const float phase = day_phase();
    const float width = sky.to - sky.from, inside = turn(phase - sky.from);
    if (inside <= width) {
        const float speed = sky.seconds > 0.0f ? width * kDayLength / sky_seconds(sky) : 0.12f;
        return std::min(speed, (width - inside) * kDayLength / std::max(dt, 1e-4f));
    }
    const float past = turn(phase - sky.to), ahead = turn(sky.from - phase);
    return past < 0.30f && past < ahead ? 0.0f : std::clamp(ahead * kDayLength / 4.0f, 1.5f, 10.0f);
}

void ensure_pistol() {
    int& level = g_inventory[(size_t)Block::LaserPistol];
    level = std::max(level, 1);
}

// O que falta para erguer estes modulos entra no inventario.
void give_missing(const std::vector<Block>& modules, bool ice) {
    std::array<int, kBlockTypeCount> need{};
    for (const Block module : modules) {
        ResourceReq parts[16];
        const int n = module_cost_breakdown(module, parts, 16);
        for (int i = 0; i < n; ++i) need[(size_t)parts[i].block] += parts[i].need;
    }
    for (int i = 0; i < kBlockTypeCount; ++i) {
        if (((Block)i == Block::Ice) != ice || need[i] <= g_inventory[i]) continue;
        add_collect_popup((Block)i, need[i] - g_inventory[i]);
        g_inventory[i] = need[i];
    }
}

void give(Block item, int count) {
    g_inventory[(size_t)item] += count;
    add_collect_popup(item, count);
}

std::vector<Block> modules_to_build() {
    std::vector<Block> modules;
    for (const Step& step : mission_at(g_progress.mission).steps)
        if (step.kind == StepKind::Build && !already_done(step)) modules.push_back(step.block);
    return modules;
}

void unlock(Block module) {
    if (module == Block::SolarPanel) g_unlocks.solar_unlocked = true;
    if (module == Block::WaterExtractor) g_unlocks.water_extractor_unlocked = true;
    if (module == Block::OxygenGenerator) g_unlocks.o2_generator_unlocked = true;
    if (module == Block::Greenhouse) g_unlocks.greenhouse_unlocked = true;
    if (module == Block::CO2Factory) g_unlocks.co2_factory_unlocked = true;
    if (module == Block::Habitat) g_unlocks.habitat_unlocked = true;
}

void begin_mission() {
    const Mission& mission = mission_at(g_progress.mission);
    g_progress.used = 0;
    g_progress.step = 0;
    const bool opens_with_scene = mission.steps.front().kind == StepKind::Scene;
    if (!opens_with_scene) announce_mission(mission, false);
    enter_step(true);
}

void finish_mission() {
    announce_mission(mission_at(g_progress.mission), true);
    apply(mission_at(g_progress.mission).done, Site::None);
    ask_checkpoint();
    ++g_progress.mission;
    g_progress.step = 0;
    g_progress.timer = 0.0f;
    g_progress.intro = kBetweenMissions;
    if (g_progress.mission >= (int)missions().size()) colony::planet_saved();
    // A proxima ainda depende do que o jogo nao tem: segue em jogo livre, sem prometer nada.
    if (g_progress.mission >= (int)missions().size() || !mission_at(g_progress.mission).ready) leave_story();
}

}  // namespace

const Mission& mission_at(int index) { return missions()[(size_t)std::clamp(index, 0, (int)missions().size() - 1)]; }

// ============================================================================ consultas

const Progress& progress() { return g_progress; }
bool story() { return g_progress.mode == Mode::Story; }
const Mission* current_mission() { return story() && g_progress.intro <= 0.0f ? &mission_at(g_progress.mission) : nullptr; }
const Step* current_step() {
    const Mission* mission = current_mission();
    return mission && g_progress.step < (int)mission->steps.size() ? &mission->steps[(size_t)g_progress.step] : nullptr;
}
bool in_scene() {
    const Step* step = current_step();
    return step && (step->kind == StepKind::Scene || step->kind == StepKind::Credits);
}
bool has(Flag flag) { return (g_progress.flags & flag) != 0; }
bool site_used(Site s) { return (g_progress.used >> (int)s & 1u) != 0; }
int choice_of(int mission) { return (int)(g_progress.choices >> (mission * 2) & 3u) - 1; }
bool post_lit(int index) { return (g_progress.flags & ((uint32_t)kPostLit1 << index)) != 0; }
SitePos site(Site s) { return g_progress.sites[(size_t)s]; }

const Prompt* prompt() { return g_run.prompt ? &*g_run.prompt : nullptr; }
bool interact_in_reach() { return g_run.prompt.has_value() || g_run.release_e; }

float day_speed() { return g_run.day_speed; }
float oxygen_use() {
    if (has(kPlantOn) && g_progress.plant >= kPlantSeconds) return 0.0f;      // planeta verde: respira-se do lado de fora
    // Na caminhada ate' a base o vazamento assusta, mas da' para chegar.
    const float leak = !story() || !has(kSuitLeak) ? 1.0f : g_progress.mission == 0 ? 1.4f : 3.0f;
    return difficulty().survival * leak;
}
bool base_powered() { return !story() || has(kBaseLit); }
bool wild_creatures() { return !story(); }
bool reserved_ground(int x, int z) {
    constexpr float kArenaKept = kArenaFlat + 20.0f;        // as pedras do impacto caem ate' 19,5 m dele
    if (const Vec2 arena = arena_center(); has(kAct4Ready) && std::hypot(arena.x - (float)x, arena.y - (float)z) < kArenaKept) return true;
    return std::any_of(g_progress.sites.begin(), g_progress.sites.end(), [&](const SitePos& s) {
        return s.valid() && std::hypot((float)(s.x - x), (float)(s.z - z)) < 32.0f;      // raio da cratera e folga
    });
}

// As luzes acendem do painel da eclusa para o fundo da base, com um pisca de lampada fria.
float base_light(float dx, float dz) {
    if (!story()) return 1.0f;
    if (!has(kBaseLit)) return 0.0f;
    const float on = g_run.lit - std::hypot(dx - 4.0f, dz - 32.0f) * 0.055f;
    if (on <= 0.0f) return 0.0f;
    if (on > 0.9f) return 1.0f;
    return std::fmod(on, 0.22f) < 0.12f ? 0.9f : 0.15f;
}

const char* recall_refusal() {
    if (!story()) return nullptr;
    if (!has(kBaseLit)) return "A base está sem energia: o retorno não responde.";
    const Step* step = current_step();
    const bool fight = step && (step->kind == StepKind::Kill || step->kind == StepKind::Defend ||
                                step->kind == StepKind::Protect || step->kind == StepKind::Boss || step->kind == StepKind::Escape);
    return fight ? "O retorno não responde durante um ataque." : nullptr;
}

float countdown() {
    const Step* step = current_step();
    if (!step || !step->sky.countdown) return -1.0f;
    const float width = step->sky.to - step->sky.from, inside = turn(day_phase() - step->sky.from);
    if (inside > width) return turn(day_phase() - step->sky.to) < 0.30f ? 0.0f : sky_seconds(step->sky);
    const float left = (width - inside) / width;
    return left < 0.002f ? 0.0f : left * sky_seconds(step->sky);
}

float alarm() {
    return story() && g_progress.mission == 0 && !site_used(Site::Lander) ? 1.0f : 0.0f;
}

bool crate_ready() {
    if (!story()) return false;
    if (g_progress.mission == 0) return !site_used(Site::Supplies) || crate_needed();
    return crate_needed();
}

const Difficulty& difficulty() {
    static constexpr Difficulty kLevels[3] = {{0.6f, 0.7f, 1.35f, -1}, {1.0f, 1.0f, 1.0f, 0}, {1.5f, 1.35f, 0.8f, 1}};
    return kLevels[std::clamp(g_settings.difficulty, 0, 2)];
}
int scaled_damage(int damage) { return std::max(1, (int)std::lround((float)damage * difficulty().damage)); }

void collect_lights(std::vector<Light2D>& out) {
    world_event_lights(out);
    act_three_lights(out);
    act_four_lights(out);
    if (!story()) {
        // As luzes que o jogador religou continuam dele no jogo livre.
        if (!(g_progress.flags & (kPostLit1 * 7u))) return;
    }
    auto lamp = [&](Site s, float height, float radius, float intensity, float r, float g, float b) {
        const SitePos at = site(s);
        if (!at.valid()) return;
        const float ground = terrain_support_y(*g_world, at.x, at.z);
        out.push_back({(float)at.x, (float)at.z, ground + height, radius, intensity, r, g, b, false, 0.0f});
    };
    for (int i = 0; i < 3; ++i)
        if (post_lit(i)) lamp((Site)((int)Site::Post1 + i), 4.4f, 24.0f, 0.95f, 1.0f, 0.90f, 0.70f);
    if (!story()) return;
    if (g_progress.mission == 0) {
        // Alarme: gira do vermelho forte ao quase apagado, uma volta por segundo.
        if (alarm() > 0.0f) lamp(Site::Lander, 2.9f, 13.0f, 0.35f + 0.65f * std::fabs(std::sin((float)game_time() * 3.4f)), 1.0f, 0.16f, 0.10f);
        else lamp(Site::Lander, 2.6f, 9.0f, 0.35f, 0.75f, 0.88f, 1.0f);
        if (!site_used(Site::Weapon)) lamp(Site::Weapon, 1.4f, 9.0f, 0.75f, 1.0f, 0.62f, 0.18f);
    }
    if (g_progress.mission == 1 && !site_used(Site::Cargo)) lamp(Site::Cargo, 1.6f, 9.0f, 0.65f, 1.0f, 0.62f, 0.18f);
    if (crate_ready()) lamp(Site::Supplies, 1.4f, 7.0f, 0.55f, 1.0f, 0.62f, 0.18f);
    if (!has(kBaseLit)) lamp(Site::Panel, 1.5f, 6.0f, 0.55f, 1.0f, 0.55f, 0.15f);
}

// ============================================================================ fluxo

static const struct { const char* name; Color color; const char* recorded_as; } kVoices[] = {
    {"LIA", ui::kLume, "lia"}, {"Dra. Helena Prado", ui::kHelena, "helena"}, {"Registro da Aurora", {176, 208, 226, 255}, "aurora"}};

void say(const std::vector<Line>& lines) {
    for (const Line& line : lines) {
        const auto& voice = kVoices[(size_t)line.voice];
        ui::campanha_radio({voice.name, voice.color, line.text, voice.recorded_as});
    }
}

const char* recorded_as(Voice voice) { return kVoices[(size_t)voice].recorded_as; }

void ask_checkpoint() { g_run.save_pending = true; }

float player_distance(float x, float z) { return std::hypot(x - g_player.pos.x, z - g_player.pos.y); }
float player_distance(SitePos at) { return player_distance((float)at.x, (float)at.z); }

void add_lamp(std::vector<Light2D>& out, Vec2 at, float up, float radius, float level, float r, float g, float b) {
    constexpr float kReach = 150.0f;
    if (level > 0.0f && player_distance(at.x, at.y) <= kReach)
        out.push_back({at.x, at.y, terrain_surface_y(*g_world, at.x, at.y) + up, radius, level, r, g, b, false, 0.0f});
}

void sound_from(float x, float z, WorldSound sound, float strength) {
    const SoundFrom here(x, z);
    play_world_sound(sound, strength);
}

void sound_from(Site where, WorldSound sound, float strength) { sound_from((float)site(where).x, (float)site(where).z, sound, strength); }

Vec2 heard_from(float x, float z) {
    constexpr float kNearby = 60.0f;
    const float dx = x - g_player.pos.x, dz = z - g_player.pos.y, share = std::min(1.0f, kNearby / std::max(1.0f, std::hypot(dx, dz)));
    return {g_player.pos.x + share * dx, g_player.pos.y + share * dz};
}

void enter_step(bool speak) {
    const Mission& mission = mission_at(g_progress.mission);
    // Feito antes da hora conta: passa direto, sem fala de quem manda fazer.
    while (g_progress.step < (int)mission.steps.size() && already_done(mission.steps[(size_t)g_progress.step])) ++g_progress.step;
    if (g_progress.step >= (int)mission.steps.size()) {
        finish_mission();
        return;
    }
    const Step& step = mission.steps[(size_t)g_progress.step];
    g_progress.count = 0;
    g_progress.wave = 0;
    g_progress.killed = {};
    g_progress.timer = 0.0f;
    if (step.kind == StepKind::Build) unlock(step.block);
    if (step.kind == StepKind::Interact && !step.early) {
        for (int i = 0; i < step.count; ++i) g_progress.used &= ~(1u << ((int)step.site + i));
    }
    if (step.kind == StepKind::Kill || step.kind == StepKind::Defend || step.kind == StepKind::Protect || step.kind == StepKind::Boss) ensure_pistol();
    step_entered(step);
    if (speak && step.kind != StepKind::Scene) say(step.lines);
    refresh_map();
}

void finish_step() {
    const Step& step = *current_step();
    step_left(step);
    if (step.kind != StepKind::Interact) {
        apply(step.effect, step.site);
        say(step.after);
    }
    if (step.checkpoint) ask_checkpoint();
    ++g_progress.step;
    enter_step(true);
}

void apply(Effect effect, Site where) {
    switch (effect) {
        case Effect::None: break;
        case Effect::GivePistol:
            ensure_pistol();
            g_selected = Block::LaserPistol;
            break;
        case Effect::LightBase:
            g_progress.flags |= kBaseLit;
            g_run.lit = 0.0f;
            break;
        case Effect::GiveIceKit:
            give_missing(modules_to_build(), true);
            break;
        case Effect::GiveBuildKit:
            give_missing(modules_to_build(), false);
            break;
        case Effect::FixSuit:
            g_progress.flags &= ~(uint32_t)kSuitLeak;
            g_player_oxygen = g_oxygen = 100.0f;
            break;
        case Effect::TakeBlackBox: g_progress.flags |= kBlackBox; break;
        case Effect::GivePostParts: g_progress.flags |= kHasPostParts; break;
        case Effect::LightPost:
            g_progress.flags |= (uint32_t)kPostLit1 << ((int)where - (int)Site::Post1);
            break;
        case Effect::PistolMk2:
            ensure_pistol();
            if (weapon_level() < 2) weapon_level_up();
            g_selected = Block::LaserPistol;
            break;
        case Effect::AlignAntenna: g_progress.flags |= kAntennaAligned; break;
        case Effect::RevealRegion:
            g_progress.flags |= kRegionRevealed;
            refresh_map();
            break;
        case Effect::MeetHelena: g_progress.flags |= kHelenaMet; break;
        case Effect::TakeLabData:
            g_progress.flags |= kLabData;
            give(Block::Components, 4);
            break;
        case Effect::HelenaHome: g_progress.flags |= kHelenaMet | kHelenaHome; break;
        case Effect::GiveComponents: give(Block::Components, 6); break;
        case Effect::Detonate: detonate(); break;
        case Effect::FindRuins: g_progress.flags |= kRuinsFound; break;
        case Effect::TakeSeed: g_progress.flags |= kHasSeed; break;
        case Effect::Thaw: start_thaw(); break;
        case Effect::PlantCharge: plant_charge(); break;
        case Effect::PistolMk3:
            ensure_pistol();
            while (weapon_level_up()) {}
            g_selected = Block::LaserPistol;
            break;
        case Effect::TakeCore: take_core(); break;
        case Effect::ThermalSuit: g_progress.flags |= kThermalSuit; break;
        case Effect::TakeBeacons:
            g_progress.flags |= kBeaconsTaken;
            sound_from(where, WorldSound::Build);
            break;
        case Effect::LightBeacon: light_beacon(where); break;
        case Effect::StartPlant: start_plant(); break;
        case Effect::CallPods: call_pods(); break;
    }
}

bool update(float dt) {
    g_run.lit += dt;
    keep_out_of_props();
    update_world_events(dt);
    update_act_three(dt);
    update_act_four(dt);
    if (g_state == GameState::Dead) return false;       // o calor ou a explosao: a etapa fica como estava
    if (!story()) {
        g_run.day_speed = 1.0f;
        g_run.prompt.reset();
        colony::update(false);
        update_checkpoint(dt);
        return false;
    }
    colony::update(true);
    // Reserva de emergencia: a obra da missao nao para no meio, e quem volta sem ar sempre enche o tanque. Comida tambem:
    // a historia nao pede estufa, e com fome o corpo nao se cura.
    if (has(kBaseLit)) {
        g_base_energy = std::max(g_base_energy, 24.0f);
        g_base_oxygen = std::max(g_base_oxygen, 12.0f);
        g_base_water = std::max(g_base_water, 12.0f);
        g_base_food = std::max(g_base_food, 12.0f);
        g_base_integrity = std::max(g_base_integrity, 30.0f);
    }
    update_checkpoint(dt);

    if (g_progress.intro > 0.0f) {
        g_run.day_speed = 0.12f;
        g_run.prompt.reset();
        g_progress.intro -= dt;
        if (g_progress.intro <= 0.0f) begin_mission();
        return false;
    }
    const Step& step = *current_step();
    g_run.day_speed = sky_speed(step.sky, dt);
    g_progress.timer += dt;
    const bool scene = in_scene();
    const bool touched = !scene && update_interactions(dt);
    if (touched || update_step(step, dt)) finish_step();
    return scene && story();
}

void start_new_game() {
    g_progress = {};
    g_run = {};
    g_progress.mode = Mode::Story;
    g_progress.flags = kSuitLeak | kCrashSite;
    g_progress.sites = compute_sites(*g_world, g_base_x, g_base_y);
    prepare_ground();
    prepare_act_three();
    prepare_act_four();
    g_progress.intro = 0.0f;
    g_run.saves = true;

    // Quem caiu com o modulo nao tem kit de colono: so' o que a historia entrega.
    g_inventory.fill(0);
    g_inventory[(size_t)Block::Iron] = 5;
    g_selected = Block::Dirt;
    g_player_oxygen = g_oxygen = 34.0f;
    g_player_water = g_water_res = 70.0f;
    g_base_energy = 60.0f;
    g_base_oxygen = 140.0f;      // enche o tanque uma vez e meia: o gerador nao e' luxo
    g_day_time = kDayLength * 0.170f;

    // Em pe' ao lado do modulo, olhando para ele e, atras dele, para a base.
    const SitePos lander = site(Site::Lander);
    const float length = std::max(1.0f, std::hypot((float)(g_base_x - lander.x), (float)(g_base_y - lander.z)));
    const float dir_x = (g_base_x - lander.x) / length, dir_z = (g_base_y - lander.z) / length;
    const float x = lander.x - dir_x * 5.4f + dir_z * 2.4f, z = lander.z - dir_z * 5.4f - dir_x * 2.4f;
    g_player.rotation = g_player.target_rotation = std::atan2(dir_x, dir_z) * (180.0f / kPi);
    if (g_player.rotation < 0.0f) g_player.rotation = g_player.target_rotation = g_player.rotation + 360.0f;
    teleport_player_to(world_to_tile(x), world_to_tile(z));
    g_camera.yaw = g_player.rotation + 180.0f;
    g_player.hp = 72;
    begin_mission();
    ask_checkpoint();
}

void start_free_game() {
    clear_panels();
    g_progress = {};
    g_run = {};
    prepare_act_three();
    refresh_map();
}

void leave_story() {
    clear_panels();
    creatures_clear_target();
    g_progress.mode = Mode::Free;
    g_progress.intro = 0.0f;
    g_run.prompt.reset();
    refresh_map();
}

void acts_done(int acts) {
    for (const Block b : {Block::SolarPanel, Block::WaterExtractor, Block::OxygenGenerator, Block::Habitat, Block::CO2Factory}) colony::note_built(b);
    for (int i = 0; i < 3; ++i) apply(Effect::LightPost, (Site)((int)Site::Post1 + i));
    apply(acts < 3 ? Effect::PistolMk2 : Effect::PistolMk3, Site::None);
    g_progress.flags |= kHasPostParts | kBlackBox | kAntennaAligned | kRegionRevealed | kHelenaMet | kHelenaHome | kChargesBlown | kRuinsFound | kRuinsOpen | kHasSeed;
    g_progress.burst = kBurstSeconds;
    g_player.hp = 100;
    g_player_oxygen = 100.0f;
    if (acts < 3) return;
    g_progress.flags |= kLakeThawed | kNestsBlown | kHasCore | kThermalSuit;
    g_progress.thaw = kThawSeconds + 1.0f;
    g_progress.eruption = kEruptionSeconds;
}

void jump_to(int mission, int step) {
    clear_panels();
    if (!g_progress.sites[(size_t)Site::Base].valid()) g_progress.sites = compute_sites(*g_world, g_base_x, g_base_y);
    prepare_ground();
    prepare_act_three();
    prepare_act_four();
    g_progress.mode = Mode::Story;
    g_progress.mission = mission;
    g_progress.step = step;
    g_progress.intro = 0.0f;
    g_progress.used = 0;
    if (mission > 0 || step > 5) g_progress.flags |= kBaseLit;
    if (mission <= 1) g_progress.flags |= kSuitLeak;
    else g_progress.flags &= ~(uint32_t)kSuitLeak;
    g_run.lit = 100.0f;
    enter_step(true);
}

// ============================================================================ eventos

void on_module_built(Block type) { colony::note_built(type); }

void on_creature_killed(const Creature& dead) {
    if (!story() || !dead.mission || (size_t)dead.type >= g_progress.killed.size()) return;    // o Guardiao nao vem em ondas
    ++g_progress.killed[(size_t)dead.type];
}

// Item gasto depois de coletado nao desfaz o que ja' se juntou.
void on_item_collected(Block item) {
    const Step* step = current_step();
    if (step && step->kind == StepKind::Collect && step->block == item) ++g_progress.count;
}

void on_vehicle(bool inside) { g_run.in_vehicle = inside; }

void on_player_died() {
    g_run.prompt.reset();
    clear_panels();
    if (g_run.saves) refresh_saved_worlds();
}

// O ponto de controle do prazo (calm) pode ter guardado o ultimo folego. Comida acima de 40 cura.
static void refill_reserves() {
    g_player_oxygen = g_oxygen = std::max(g_player_oxygen, 60.0f);
    g_player_water = g_water_res = std::max(g_player_water, 50.0f);
    g_player_food = std::max(g_player_food, 60.0f);
    g_base_oxygen = std::max(g_base_oxygen, 40.0f);
    g_base_water = std::max(g_base_water, 20.0f);
    g_base_integrity = std::max(g_base_integrity, 35.0f);
}

// Vida cheia: quem chegou ferido a um chefe nao repete a luta ja' perdendo.
void after_return() {
    g_player.hp = 100;
    refill_reserves();
    notify_player_respawned();
}

void after_load() {
    if (!story()) return;
    g_player.hp = std::max(g_player.hp, 35);
    refill_reserves();
}

}  // namespace campaign
