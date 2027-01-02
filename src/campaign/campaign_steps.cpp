// O que cada tipo de etapa faz a cada quadro.

#include "campaign/campaign_state.h"

#include "actions.h"
#include "audio.h"
#include "campaign/campaign_act3.h"
#include "campaign/campaign_act4.h"
#include "campaign/colony.h"
#include "camera.h"
#include "creatures.h"
#include "game_state.h"
#include "interiors.h"
#include "inventory_crafting.h"
#include "math_core.h"
#include "modules_building.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "rumble.h"
#include "terrain_surface.h"
#include "ui/hud.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <string_view>

extern int g_base_x, g_base_y;

namespace campaign {
namespace {

constexpr float kReach = 3.2f;              // alcance da mao
constexpr float kReleaseSeconds = 0.2f;     // soltar E zera o anel
constexpr int kSpawnTries = 3;              // depois disso a criatura nasce num anel largo em volta
constexpr float kGuardReach = 70.0f;        // longe disto quem protege abandonou o posto
constexpr float kProtectPause = 6.0f;
constexpr float kChoiceSeconds = 0.8f, kSkipSeconds = 1.2f;

Site offset(Site first, int i) { return (Site)((int)first + i); }

// Obelisco errado: a sequencia recomeca, e so' ela.
void lose_sequence(const Step& step, Site where) {
    for (int i = 0; i < step.count; ++i) g_progress.used &= ~(1u << (int)offset(step.site, i));
    g_progress.count = 0;
    const SoundFrom here((float)site(where).x, (float)site(where).z);
    play_creature_stomp_sound(0.7f);
    ui::avisar("Símbolo fora de ordem. Os obeliscos se apagaram.", ui::TipoAviso::Aviso);
    if (++g_run.wrong_order % 2 == 0)
        say({{Voice::Lia, "A parede atrás do altar conta: um ponto, dois pontos, três pontos. Siga os símbolos dela."}});
}

bool is_fight(StepKind kind) {
    return kind == StepKind::Kill || kind == StepKind::Defend || kind == StepKind::Protect || kind == StepKind::Boss;
}

bool built(Block module) {
    return colony::ever_built(module) ||
           std::any_of(g_modules.begin(), g_modules.end(), [&](const Module& m) { return m.type == module; });
}

bool under_construction(Block module) {
    return std::any_of(g_construction_queue.begin(), g_construction_queue.end(),
                       [&](const ConstructionJob& job) { return job.active && job.module_type == module; });
}

bool all_used(const Step& step) {
    for (int i = 0; i < step.count; ++i)
        if (!site_used(offset(step.site, i))) return false;
    return true;
}

// ============================================================================ interagir

// Segurou ate' o fim em `where`. Devolve true se isso termina a etapa atual.
bool touched(int index, Site where) {
    const Step& step = mission_at(g_progress.mission).steps[(size_t)index];
    if (step.ordered && where != next_obelisk()) {
        lose_sequence(step, where);
        refresh_map();
        return false;
    }
    g_progress.used |= 1u << (int)where;
    if (step.ordered) {
        sound_from(where, WorldSound::Steam);
        if (all_used(step)) start_boss_calm();
    }
    apply(step.effect, where);
    const bool current = index == g_progress.step;
    if (all_used(step)) say(step.after);
    else ask_checkpoint();
    if (current) {
        g_progress.count = 0;
        for (int i = 0; i < step.count; ++i) g_progress.count += site_used(offset(step.site, i));
    }
    refresh_map();
    return current && all_used(step);
}

// Repoe exatamente o que falta para a obra da etapa: gastar as pecas em outra coisa nao trava a missao.
void refill_from_crate() {
    const Block module = current_step()->block;
    ResourceReq parts[16];
    const int n = module_cost_breakdown(module, parts, 16);
    for (int i = 0; i < n; ++i) {
        if (parts[i].have >= parts[i].need) continue;
        g_inventory[(size_t)parts[i].block] = parts[i].need;
        add_collect_popup(parts[i].block, parts[i].need - parts[i].have);
    }
}

// ============================================================================ luta

int scaled(int count) {
    const int bonus = difficulty().squad;
    if (bonus < 0) return count > 2 ? count - 1 : count;
    return count > 1 ? count + bonus : count;
}

const Wave* wave_of(const Step& step, int wave) {
    return wave < (int)step.waves.size() ? &step.waves[(size_t)wave] : nullptr;
}

int alive(EnemyType type) {
    return (int)std::count_if(g_creatures.begin(), g_creatures.end(),
                              [&](const Creature& c) { return c.mission && c.type == type; });
}

bool good_ground(float x, float z, bool any_height) {
    const int tx = world_to_tile(x), tz = world_to_tile(z);
    if (!g_world->in_bounds(tx, tz) || !walkable(*g_world, tx, tz) || g_world->get_ground(tx, tz) == Block::Ice) return false;
    if (std::hypot(x - g_base_x, z - g_base_y) < 42.0f) return false;
    return any_height || std::fabs(terrain_surface_y(*g_world, x, z) - g_player.pos_y) < 14.0f;
}

// Direcao de onde vem a criatura `index`: a primeira do jogo fica entre o jogador e a base; a emboscada
// vem pelas costas de quem volta; o ataque a' base vem de fora dela, espalhado.
float approach_angle(const Step& step, int index) {
    const float to_base = std::atan2(g_base_y - g_player.pos.y, g_base_x - g_player.pos.x);
    if (step.kind == StepKind::Protect) return to_base + ((float)(index % 5) - 2.0f) * 0.80f;      // da margem, nao do meio do gelo
    if (step.kind == StepKind::Defend) return to_base + kPi + ((float)(index % 5) - 2.0f) * 0.62f;
    return step.site != Site::None ? to_base : to_base + kPi + ((float)(index % 3) - 1.0f) * 0.55f;
}

// Em volta de quem elas nascem: do jogador ou, na etapa de proteger, do objeto.
Vec2 target_of(const Step& step) {
    if (step.kind != StepKind::Protect) return g_player.pos;
    return {(float)site(step.site).x, (float)site(step.site).z};
}

// Falso = nao achou lugar. Com o jogador no meio da base ou voando alto o leque de sempre nunca serve: depois
// de algumas falhas vale qualquer lado e altura, fora da base e ainda dentro do que a criatura vem buscar.
bool spawn(const Step& step, EnemyType type, int index, const CreatureReach& reach) {
    const bool wide = g_run.misses >= kSpawnTries;
    const bool first_contact = step.kind == StepKind::Kill && step.site != Site::None;
    const float angle = approach_angle(step, index);
    const Vec2 around = target_of(step);
    const float near = step.kind == StepKind::Defend ? 27.0f : first_contact ? 26.0f : 20.0f;
    for (int attempt = 0; attempt < (wide ? 160 : 60); ++attempt) {
        const float spread = 0.15f + 0.05f * (float)attempt;      // abre o leque ate' achar chao firme
        const float a = angle + (rng_next_f01() * 2.0f - 1.0f) * (wide ? kPi : spread);
        const float d = wide ? 20.0f + rng_next_f01() * (40.0f + 0.4f * (float)attempt) : near + rng_next_f01() * 8.0f;
        const float x = around.x + std::cos(a) * d, z = around.y + std::sin(a) * d;
        if (!good_ground(x, z, wide) || !creatures_can_appear(type, x, z, attempt < (wide ? 110 : 40))) continue;
        if (!reach.from(x, z) && !(wide && attempt >= 130)) continue;      // sem passagem ela ficaria presa
        Creature c = make_creature(type, x, z);
        c.yaw = std::atan2(g_player.pos.y - z, g_player.pos.x - x);
        c.mission = true;
        c.hunting = !first_contact;
        if (step.kind == StepKind::Boss) c.hp = c.max_hp = c.max_hp * 5 / 2;
        g_creatures.push_back(c);
        return true;
    }
    return false;
}

bool reinforced_posts() { return choice_of(3) == 0; }
bool fed_suit() { return choice_of(3) == 1; }

// true = a ultima onda caiu.
bool update_waves(const Step& step, float dt) {
    if (interior_at(g_player.pos.x, g_player.pos.y) >= 0) return false;   // dentro da base ninguem nasce
    if (kills_in_wave() >= wave_size(step, g_progress.wave)) {
        ++g_progress.wave;
        g_progress.killed = {};
        g_run.spawned = false;
        g_run.pause = step.seconds * (reinforced_posts() ? 1.6f : 1.0f);
        if (step.kind == StepKind::Protect) g_run.pause = kProtectPause;
        if (step.kind == StepKind::Defend) g_run.pause *= 0.55f + 0.15f * (float)(post_lit(0) + post_lit(1) + post_lit(2));
        if (g_progress.wave >= (int)step.waves.size()) return true;
        ask_checkpoint();
        return false;
    }
    if (g_run.pause > 0.0f) {
        g_run.pause -= dt;
        // Respiro: a energia no traje cura enquanto a proxima onda nao vem.
        if (step.kind == StepKind::Defend && fed_suit() && !g_run.spawned) {
            g_run.healing += dt * 6.0f;
            const int whole = (int)g_run.healing;
            g_run.healing -= (float)whole;
            g_player.hp = std::min(100, g_player.hp + whole);
        }
        return false;
    }
    // A primeira do jogo comeca distraida; se ninguem for ate' ela, ela vem.
    if (step.kind == StepKind::Kill && g_progress.timer > 18.0f)
        for (Creature& c : g_creatures) c.hunting = c.hunting || c.mission;
    int index = 0;
    for (const Squad& squad : *wave_of(step, g_progress.wave)) {
        int missing = scaled(squad.count) - g_progress.killed[(size_t)squad.type] - alive(squad.type);
        if (missing <= 0) {
            index += alive(squad.type);
            continue;
        }
        const Vec2 around = target_of(step);
        const CreatureReach reach(squad.type, around.x, around.y);
        for (; missing > 0; --missing) {
            g_run.misses = spawn(step, squad.type, index++, reach) ? 0 : g_run.misses + 1;
            if (g_run.spawned) {        // repoe quem sumiu longe ou no gelo, uma por vez
                g_run.pause = 2.5f;
                return false;
            }
        }
        index += alive(squad.type);
    }
    g_run.spawned = true;
    return false;
}

// O Guardiao tem luta propria (creatures/boss.cpp); o outro chefe, nas ruinas, e' um Alfa reforcado.
bool is_guardian(const Step& step) { return step.kind == StepKind::Boss && step.site == Site::Seeder; }

// true = ele caiu.
bool update_guardian(float dt) {
    // A vitoria vale na queda: quem morre enquanto ele ainda desaba nao luta de novo.
    const BossStage stage = boss_state().stage;
    if (stage != BossStage::None) return stage == BossStage::Dying || stage == BossStage::Dead;
    // Sobe da areia no meio da arena, diante da Sementeira, ou no primeiro lugar em que cabe.
    const Vec2 middle = arena_center();
    // Se nao couber em nenhum, o menos apertado: a etapa nunca fica sem chefe.
    g_run.pause -= dt;
    if (g_run.pause > 0.0f) return false;
    g_run.pause = 2.0f;                       // a busca e' pesada: nao se repete a cada quadro
    int least = 1000;
    float best_x = 0.0f, best_z = 0.0f;
    for (float out = 0.0f; out <= 88.0f; out += 4.0f) {
        const int ways = out <= 40.0f ? 12 : 24;
        for (int i = 0; i < ways; ++i) {
            const float a = (float)i * 2.0f * kPi / (float)ways, x = middle.x + out * std::cos(a), z = middle.y + out * std::sin(a);
            if (std::hypot(x - g_player.pos.x, z - g_player.pos.y) <= 14.0f) continue;
            const int crowded = boss_crowding(x, z);
            if (crowded == 0 && boss_spawn(x, z)) return false;
            if (crowded < 0 || crowded >= least) continue;
            least = crowded;
            best_x = x;
            best_z = z;
        }
    }
    if (least < 1000) boss_spawn(best_x, best_z, true);
    return false;
}

bool update_protect(const Step& step, float dt) {
    if (g_run.object_life <= 0.0f) {
        lose_post();
        g_progress.timer = 0.0f;
        g_progress.wave = 0;
        ui::avisar("Sonda quebrada. A contagem recomeça.", ui::TipoAviso::Critico);
        say({{Voice::Lia, "Quebraram a sonda. Tenho peças para mais uma. Fique perto e atire em quem encostar nela."}});
        return false;
    }
    if (!hold_post(site(step.site), probe_hit)) {
        g_progress.timer = std::max(0.0f, g_progress.timer - dt);
        return false;
    }
    update_waves(step, dt);
    g_progress.wave = std::min(g_progress.wave, (int)step.waves.size() - 1);      // enquanto durar, elas nao param de vir
    return g_progress.timer >= step.seconds;
}

// ============================================================================ escolha e cena

bool update_choice(const Step& step, float dt) {
    int held = -1;
    if (act_down(Act::OptionOne)) held = 0;
    else if (act_down(Act::OptionTwo)) held = 1;
    if (held != g_run.option) g_run.option_hold = 0.0f;
    g_run.option = held;
    if (held >= 0) g_run.option_hold += dt / kChoiceSeconds;
    show_choice(step);
    if (g_run.option_hold < 1.0f) return false;
    const int shift = g_progress.mission * 2;
    g_progress.choices = (g_progress.choices & ~(3u << shift)) | (uint32_t)(held + 1) << shift;
    return true;
}

void hold_to_skip(float dt) {
    const bool down = act_down(Act::SkipScene);
    g_run.release_skip = g_run.release_skip && down;
    if (down && !g_run.release_skip) g_run.skip += dt / kSkipSeconds;
    else g_run.skip = std::max(0.0f, g_run.skip - dt / kReleaseSeconds);
}

// Uma fala da cena por vez; verdadeiro quando a ultima acaba. Antes dela termina o que o radio vinha dizendo.
bool speak_scene(const Step& step, float dt) {
    if (!ui::campanha_radio_no_ar().empty()) return false;
    const Line& line = step.lines[(size_t)g_run.line];
    const size_t next = (size_t)g_run.line + 1, count = step.lines.size();
    if (g_run.line_time <= 0.0f) {
        play_voice_line(recorded_as(line.voice), line.text);
        if (next < count) prepare_voice_line(recorded_as(step.lines[next].voice), step.lines[next].text);
    }
    g_run.line_time += dt;
    // Com duracao propria, as falas se espalham por ela: ha' o que olhar entre uma e outra.
    const float reading = 1.6f + 0.05f * (float)std::string_view(line.text).size();
    if (g_run.line_time < std::max(reading, step.seconds / (float)count) || voice_line_playing()) return false;
    g_run.line_time = 0.0f;
    return (size_t)++g_run.line >= count;
}

bool update_scene(const Step& step, float dt) {
    hold_to_skip(dt);
    const bool over = speak_scene(step, dt);
    if (g_progress.mission == kRainMission) {
        watch_the_sky(g_progress.timer, dt);
    } else {
        // A camera comeca no visor e recua ate' a distancia normal.
        const float total = (float)step.lines.size() * 6.0f;
        g_camera.distance = 2.4f + 3.2f * smoothstep01(0.0f, total, g_progress.timer);
        update_camera_for_frame();
    }
    if (over) return true;
    if (g_run.skip >= 1.0f) {
        ui::campanha_calar();
        return true;
    }
    show_scene(step);
    return false;
}

bool update_credits(float dt) {
    hold_to_skip(dt);
    watch_the_sky(100.0f, dt);             // a cena anterior ja' ergueu o olhar: ele fica la'
    if (g_progress.timer >= ui::kSegundosDoFinal || g_run.skip >= 1.0f) return true;
    const ui::TelaFinal credits{g_progress.timer, std::min(1.0f, g_run.skip)};
    ui::campanha_final(&credits);
    return false;
}

}  // namespace

// ============================================================================ sonda e farol

bool hold_post(SitePos post, void (*hit)(int damage)) {
    const bool there = player_distance(post) <= kGuardReach;
    if (there) creatures_set_target({(float)post.x, (float)post.z, 1.3f, hit});
    else creatures_clear_target();
    return there;
}

void lose_post() {
    g_run.object_life = 1.0f;
    g_run.spawned = false;
    g_run.pause = kProtectPause;
    g_progress.killed = {};
    creatures_dismiss_mission();
}

// ============================================================================ consultas da luta

int wave_size(const Step& step, int wave) {
    int total = 0;
    if (const Wave* squads = wave_of(step, wave))
        for (const Squad& squad : *squads) total += scaled(squad.count);
    return total;
}

int kills_in_wave() {
    int total = 0;
    const Step* step = current_step();
    if (const Wave* squads = step ? wave_of(*step, g_progress.wave) : nullptr)
        for (const Squad& squad : *squads) total += std::min(g_progress.killed[(size_t)squad.type], scaled(squad.count));
    return total;
}

const Creature* nearest_target() {
    const Creature* best = nullptr;
    float best2 = 1e18f;
    for (const Creature& c : g_creatures) {
        if (!c.mission) continue;
        const float dx = c.x - g_player.pos.x, dz = c.z - g_player.pos.y, d2 = dx * dx + dz * dz;
        if (d2 >= best2) continue;
        best2 = d2;
        best = &c;
    }
    return best;
}

bool crate_needed() {
    const Step* step = current_step();
    return step && step->kind == StepKind::Build && !built(step->block) && !under_construction(step->block) &&
           !can_afford(get_module_cost(step->block));
}

// ============================================================================ etapas

bool already_done(const Step& step) {
    if (step.chosen >= 0 && choice_of(g_progress.mission) != step.chosen) return true;
    switch (step.kind) {
        case StepKind::Build: return built(step.block);
        case StepKind::Interact:
            if (step.effect == Effect::FixSuit && !has(kSuitLeak)) return true;
            return step.early && all_used(step);
        case StepKind::Collect: {
            if (g_inventory[(size_t)step.block] >= step.count) return true;
            // Sem obra pendente que use o item, juntar mais nao serve para nada.
            bool any = false, pending = false;
            for (const Step& other : mission_at(g_progress.mission).steps) {
                if (other.kind != StepKind::Build) continue;
                any = true;
                pending = pending || !built(other.block);
            }
            return any && !pending;
        }
        default: return false;
    }
}

void step_entered(const Step& step) {
    g_run.line = 0;
    g_run.line_time = g_run.skip = g_run.hold = g_run.option_hold = 0.0f;
    g_run.release_skip = true;
    g_run.hold_site = Site::None;
    g_run.option = -1;
    g_run.spawned = false;
    g_run.misses = 0;
    g_run.object_life = 1.0f;
    g_run.wrong_order = 0;
    g_run.scan_left = 0.0f;
    g_run.prompt.reset();
    creatures_clear_target();
    g_run.pause = step.kind == StepKind::Defend || step.kind == StepKind::Protect ? 5.0f : step.kind == StepKind::Kill && step.site == Site::None ? 0.8f : 0.0f;
    if (step.kind == StepKind::Collect) {
        g_progress.count = std::max(g_progress.count, std::min(g_inventory[(size_t)step.block], step.count));
        if (g_selected == Block::LaserPistol) ui::alternar_arma();   // com a pistola na mao nao se quebra gelo
        bool shown = false;
        show_tip("{usar}", "Segure para quebrar o gelo", shown);
    }
    if (is_guardian(step)) {
        boss_reset();
        raise_petals();
    }
    if (is_fight(step.kind)) g_selected = Block::LaserPistol;
    if (step.kind == StepKind::Defend) creatures_dismiss_mission();      // a visita que sobrou dos farois contaria na primeira onda
    if (step.kind == StepKind::Scene) g_player.vel = {};
    if (step.kind == StepKind::Credits) play_music_cue(MusicCue::Credits);
    if (step.kind == StepKind::Build) {
        bool shown = false;
        show_tip("{construir}", "Abrir construção", shown);
    }
    if (step.by_scanner) {
        bool shown = false;
        show_tip("{scanner}", "Usar o scanner: ele aponta o sinal por alguns segundos", shown);
    }
    if (step.kind == StepKind::Interact && g_progress.mission == 0 && g_progress.step == 1) {
        bool shown = false;
        show_tip("<{andar}|{olhar}>", "<Andar. Segure o botão do meio para olhar em volta|Olhar em volta>", shown);
    }
}

void step_left(const Step& step) {
    // Quem sobrou nao persegue o jogador pela etapa seguinte, nem segura o ponto de controle: nem as da missao, nem as
    // da regiao que o barulho atraiu, nem a matilha que um Alfa chamou antes de cair.
    if (is_fight(step.kind)) {
        creatures_dismiss_mission();
        creatures_scatter(g_player.pos.x, g_player.pos.y, 60.0f);
    }
    creatures_clear_target();
    clear_panels();
    g_run.prompt.reset();
}

bool update_interactions(float dt) {
    g_run.release_e = g_run.release_e && act_down(Act::Interact);
    if (g_run.release_e) return false;
    const Mission& mission = mission_at(g_progress.mission);
    const Step& now = mission.steps[(size_t)g_progress.step];
    int best_step = -1;
    Site best_site = Site::None;
    float best = kReach;
    auto consider = [&](int index, Site where) {
        const SitePos at = site(where);
        if (!at.valid() || player_distance(at) >= best) return;
        best = player_distance(at);
        best_step = index;
        best_site = where;
    };
    if (!is_fight(now.kind) && now.kind != StepKind::Choose) {
        for (int i = g_progress.step; i < (int)mission.steps.size(); ++i) {
            const Step& step = mission.steps[(size_t)i];
            if (step.kind != StepKind::Interact || (i != g_progress.step && !step.early)) continue;
            for (int k = 0; k < step.count; ++k)
                if (!site_used(offset(step.site, k))) consider(i, offset(step.site, k));
        }
    }
    const bool refill = crate_needed() && player_distance(site(Site::Supplies)) < best;
    if (refill) best_site = Site::Supplies;

    if (best_site == Site::None) {
        g_run.prompt.reset();
        g_run.hold = 0.0f;
        g_run.hold_site = Site::None;
        return false;
    }
    if (g_run.in_vehicle) {          // as maos estao no volante
        g_run.hold = 0.0f;
        g_run.hold_site = Site::None;
        g_run.prompt = Prompt{(float)site(best_site).x, (float)site(best_site).z, "Sair do rover", 0.0f, "{entrar}"};
        return false;
    }
    if (best_site != g_run.hold_site) g_run.hold = 0.0f;
    g_run.hold_site = best_site;
    const float seconds = refill ? 0.9f : mission.steps[(size_t)best_step].seconds;
    if (act_down(Act::Interact)) g_run.hold += dt / std::max(0.05f, seconds);
    else g_run.hold = std::max(0.0f, g_run.hold - dt / kReleaseSeconds);

    const SitePos at = site(best_site);
    g_run.prompt = Prompt{(float)at.x, (float)at.z, refill ? "Pegar as peças que faltam" : mission.steps[(size_t)best_step].action,
                          std::min(1.0f, g_run.hold)};
    if (g_run.hold < 1.0f) return false;
    rumble(Rumble::Done);
    g_run.hold = 0.0f;
    g_run.release_e = true;
    g_run.prompt.reset();
    if (refill) {
        refill_from_crate();
        return false;
    }
    return touched(best_step, best_site);
}

// A cena para o corpo onde ele esta': quem chega a ela pulando ou de jato espera os pes no chao.
static bool airborne_before_scene() {
    const auto& steps = current_mission()->steps;
    const size_t next = (size_t)g_progress.step + 1;
    return next < steps.size() && steps[next].kind == StepKind::Scene && !g_run.in_vehicle && !g_player.on_ground && !g_physics.in_water;
}

bool update_step(const Step& step, float dt) {
    switch (step.kind) {
        case StepKind::GoTo:
        case StepKind::Drive:
            if (airborne_before_scene()) return false;
            if (player_distance(site(step.site)) <= step.radius) return true;
            // O interior da base fica noutro canto do mapa: entrar nela nao e' sair de perto.
            return step.leave != Site::None && interior_at(g_player.pos.x, g_player.pos.y) < 0 && player_distance(site(step.leave)) >= step.leave_by;
        case StepKind::Collect:
            g_progress.count = std::max(g_progress.count, std::min(g_inventory[(size_t)step.block], step.count));
            return g_progress.count >= step.count || already_done(step);
        case StepKind::Build: return built(step.block);
        case StepKind::Kill:
        case StepKind::Defend:
        case StepKind::Boss: {
            if (is_guardian(step)) return update_guardian(dt);           // ele mesmo cuida da barra
            const bool at_post = !defending_beacon() || guard_beacon(dt);
            const bool won = at_post && update_waves(step, dt);
            show_fight(step);
            return won;
        }
        case StepKind::Protect: {
            const bool held = update_protect(step, dt);
            show_fight(step);
            return held;
        }
        case StepKind::Escape: return escaped(step);
        case StepKind::Choose: return update_choice(step, dt);
        case StepKind::Scene:  return update_scene(step, dt);
        case StepKind::Credits: return update_credits(dt);
        case StepKind::Interact:
            // Quem termina e' update_interactions(); aqui so' o prazo, que nunca prende o jogador.
            if (countdown() != 0.0f) return false;
            say({{Voice::Lia, "Escureceu. Seguimos com a luz que temos."}});
            return true;
    }
    return false;
}

}  // namespace campaign
