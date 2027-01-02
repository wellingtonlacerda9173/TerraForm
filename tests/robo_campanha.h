#pragma once

// O robo que joga a campanha pelos mesmos caminhos do jogador, partilhado por test_campanha.cpp e test_ato2.cpp.

#include "test_framework.h"

#include "camera.h"
#include "campaign/campaign.h"
#include "campaign/campaign_act3.h"
#include "campaign/campaign_act4.h"
#include "campaign/campaign_state.h"
#include "campaign/colony.h"
#include "campaign/death.h"
#include "campaign/helena.h"
#include "creatures/internal.h"
#include "game_clock.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "items_particles.h"
#include "math_core.h"
#include "modules_building.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "save_format.h"
#include "save_load.h"
#include "terrain_surface.h"
#include "ui/hud.h"
#include "ui/map_screen.h"
#include "ui/menu_data.h"
#include "ui_menu.h"
#include "win32_platform.h"
#include "world.h"
#include "world_slots.h"
#include "lighting.h"
#include "sky.h"
#include "weather.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <memory>

extern int g_base_x, g_base_y;
extern float g_day_time, g_base_oxygen, g_player_oxygen, g_player_water, g_terraform;
extern GameSettings g_settings;
extern bool g_show_build_menu;
extern int g_build_menu_selection;

using namespace campaign;

namespace {

constexpr float kDt = 1.0f / 60.0f;

// Gerar o planeta e' o caro; a mesma semente serve a varios testes.
const World& planet(unsigned seed) {
    static std::vector<std::unique_ptr<World>> made;
    for (const auto& world : made)
        if (world->seed == seed) return *world;
    made.push_back(std::make_unique<World>(kWorldWidth, kWorldHeight, seed));
    if (made.size() > 3) made.erase(made.begin());
    return *made.back();
}

void begin(unsigned seed) {
    start_world_from_copy(planet(seed));
    start_new_game();
}

float distance_to(SitePos at) { return std::hypot(at.x - g_player.pos.x, at.z - g_player.pos.y); }

class Robot {
public:
    float played = 0.0f;       // segundos de jogo
    int deaths = 0;
    float lowest_oxygen = 100.0f;
    float longest_unsaved = 0.0f;

    void frame() {
        game_clock_advance();
        update_game(kDt);
        played += kDt;
        lowest_oxygen = std::min(lowest_oxygen, g_player_oxygen);
        longest_unsaved = std::max(longest_unsaved, g_run.since_save);
        if (g_state == GameState::Dead) come_back();
    }

    void press(int key) {
        simulate_key(key, true);
        frame();
        simulate_key(key, false);
        frame();
    }

    void release() {
        for (const int key : {KEY_W, KEY_E, KEY_SPACE, KEY_ONE, KEY_TWO, KEY_LEFT_SHIFT, KEY_B, KEY_S, KEY_ENTER, KEY_T}) simulate_key(key, false);
        simulate_mouse_button(MOUSE_BUTTON_LEFT, false);
    }

    // O menu de morte: um segundo de guarda e Enter em "Voltar ao ultimo ponto".
    void come_back() {
        ++deaths;
        if (std::getenv("CAMPANHA_DIARIO")) {
            std::printf("      %6.1f s  morreu: %s  (%.0f s depois do ultimo ponto de controle%s; perseguindo:", played, death_text(0).c_str(), g_run.since_save,
                        g_run.save_pending ? ", outro pedido" : "");
            tell_chasers();
            std::printf(")\n");
        }
        release();
        REQUIRE(deaths < 12);
        for (int i = 0; i < 300 && g_state == GameState::Dead; ++i) {
            simulate_key(KEY_ENTER, i > 90 && i % 20 < 5);
            game_clock_advance();
            update_game(kDt);
        }
        simulate_key(KEY_ENTER, false);
        REQUIRE(g_state == GameState::Playing);
        m_path_to = {};
    }

    void look_toward(float x, float z) {
        const float dx = x - g_player.pos.x, dz = z - g_player.pos.y;
        g_camera.yaw = std::atan2(-dx, -dz) * (180.0f / kPi);
    }

    // Andando ha' 8 s no mesmo lugar (colado numa pedra, indo e voltando): larga o caminho e sai para outro lado.
    bool shaken_loose() {
        const bool resumed = played - m_walked > 1.0f;
        m_walked = played;
        if (resumed || played - m_checked > 8.0f) {
            const bool nowhere = !resumed && std::hypot(g_player.pos.x - m_mark.x, g_player.pos.y - m_mark.y) < 3.0f;
            m_shake = nowhere ? played + 1.5f : 0.0f;
            m_shake_to += nowhere ? 2.4f : 0.0f;
            m_checked = played;
            m_mark = g_player.pos;
        }
        if (played >= m_shake) return false;
        look_toward(g_player.pos.x + std::cos(m_shake_to), g_player.pos.y + std::sin(m_shake_to));
        simulate_key(KEY_W, true);
        frame();
        return true;
    }

    // Um quadro andando pelo caminho a pe' ate' (x, z).
    void walk(SitePos to) {
        if (shaken_loose()) return;
        if (to.x != m_path_to.x || to.z != m_path_to.z) {
            m_field = path_around(to);
            m_path_to = to;
            m_stuck = 0.0f;
        }
        int x = world_to_tile(g_player.pos.x), z = world_to_tile(g_player.pos.y);
        // Fora do campo (em cima de pedra): a vizinha que serve.
        const bool lost = m_field.at(x, z) == WalkField::kFar;
        for (int r = 0; r < 40 && m_field.at(x, z) == WalkField::kFar; ++r)
            for (int dz = -r; dz <= r; ++dz)
                for (int dx = -r; dx <= r; ++dx)
                    if (m_field.at(world_to_tile(g_player.pos.x) + dx, world_to_tile(g_player.pos.y) + dz) != WalkField::kFar) {
                        x = world_to_tile(g_player.pos.x) + dx;
                        z = world_to_tile(g_player.pos.y) + dz;
                    }
        for (int ahead = 0; ahead < 4; ++ahead) {
            int best_x = x, best_z = z;
            for (int dz = -1; dz <= 1; ++dz)
                for (int dx = -1; dx <= 1; ++dx)
                    if (m_field.at(x + dx, z + dz) < m_field.at(best_x, best_z)) {
                        best_x = x + dx;
                        best_z = z + dz;
                    }
            if (ahead > 0 && !clear_line((float)best_x, (float)best_z)) break;   // nao corta caminho por dentro da pedra
            x = best_x;
            z = best_z;
        }
        look_toward((float)x, (float)z);
        const Vec2 before = g_player.pos;
        simulate_key(KEY_W, true);
        m_stuck = std::hypot(g_player.pos.x - m_last.x, g_player.pos.y - m_last.y) < 0.6f ? m_stuck + kDt : 0.0f;
        if (m_stuck == 0.0f) m_last = before;
        // Um meteoro pode ter mudado o relevo no caminho: procura outro.
        if (m_stuck > 5.0f) {
            m_path_to = {};
            m_last = {};
        }
        // Pulo no degrau; preso entre pedras numa ladeira, a mochila a jato, como o jogador faria.
        const bool hop = m_stuck > 0.8f && std::fmod(m_stuck, 1.0f) < 0.2f, jet = m_stuck > 2.5f && std::fmod(m_stuck, 4.0f) > 2.5f;
        // Recuando de uma criatura ele pode descer um barranco que nao se sobe andando: volta voando.
        const bool climb = lost && m_field.at(x, z) != WalkField::kFar && std::hypot((float)x - g_player.pos.x, (float)z - g_player.pos.y) > 3.0f &&
                           g_player.jetpack_fuel > 5.0f && std::fmod(played, 5.0f) > 0.3f;
        simulate_key(KEY_SPACE, hop || jet || climb);
        frame();
    }

    void stop() {
        simulate_key(KEY_W, false);
        simulate_key(KEY_SPACE, false);
    }

    void shoot(const Creature& target) {
        look_toward(target.x, target.z);
        shoot_at({target.x, target.y + 0.45f, target.z});
    }

    // Um clique por recarga: apertado durante ela, o tiro sairia no quadro do jogo, para onde a camera olha.
    void shoot_at(Vector3 at) {
        g_selected = Block::LaserPistol;
        simulate_key(KEY_E, false);
        const bool full = laser_charge() >= 1.0f;
        if (laser_cooldown_fraction() > 0.0f || (laser_charge() > 0.0f && !full)) return;
        const Vec3 eye = {g_player.pos.x, g_player.pos_y + 1.6f, g_player.pos.y}, to = vec3_sub({at.x, at.y, at.z}, eye);
        // Sem janela nao ha tamanho de tela para o raio do mouse: o tiro sai do olho, pela mesma funcao.
        simulate_mouse_button(MOUSE_BUTTON_LEFT, !full);
        try_fire_laser_pistol(eye, vec3_scale(to, 1.0f / std::sqrt(vec3_dot(to, to))), 0.0f);
        if (!charges) simulate_mouse_button(MOUSE_BUTTON_LEFT, false);
    }
    bool charges = false;       // aperta, segura ate' encher e solta, em vez de clicar

    // Seis segundos atirando sem tirar vida: dois segundos andando de lado.
    bool shots_blocked(const Creature& target) {
        if (target.hp != m_target_hp) {
            m_target_hp = target.hp;
            m_hurt_at = played;
        }
        if (played - m_hurt_at > 8.0f) m_hurt_at = played;
        return played - m_hurt_at > 6.0f;
    }

    void fight() {
        const Creature* target = nearest_target();
        if (!target) {
            stop();
            frame();
            return;
        }
        const float away = std::hypot(target->x - g_player.pos.x, target->z - g_player.pos.y);
        shoot(*target);
        // Recua de quem chega perto, como qualquer jogador; e da' a volta quando os tiros param numa pedra.
        if (shots_blocked(*target)) {
            g_camera.yaw += 80.0f;
            simulate_key(KEY_W, true);
        } else if (away < 9.0f) {
            g_camera.yaw += 180.0f;
            simulate_key(KEY_W, true);
        } else if (away > 28.0f) {
            simulate_key(KEY_W, true);
        } else {
            stop();
        }
        frame();
    }

    void build() {
        const Block module = current_step()->block;
        if (g_construction_queue.empty()) {
            stop();
            if (crate_needed()) return use(Site::Supplies);
            press(KEY_B);
            REQUIRE(g_show_build_menu);
            auto chosen = [&] { return kBuildables[g_build_menu_selection].type == module; };
            for (int category = 0; category < 6 && !chosen(); ++category) {
                for (int i = 0; i < 6 && !chosen(); ++i) press(KEY_S);
                if (!chosen()) press(KEY_D);
            }
            REQUIRE(chosen());
            press(KEY_ENTER);
            if (g_show_build_menu) press(KEY_ESCAPE);
        }
        frame();
    }

    void use(Site where) {
        const SitePos at = site(where);
        if (distance_to(at) > 2.6f) {
            simulate_key(KEY_E, false);
            walk(at);
            return;
        }
        stop();
        look_toward(at.x, at.z);
        simulate_key(KEY_E, true);
        frame();
    }

    // Quebra o gelo mais perto do jogador; o bloco cai no chao e e' recolhido como sempre.
    void gather(const Step& step) {
        const SitePos at = site(step.site);
        if (distance_to(at) > 5.0f && !m_mining) return walk(at);
        m_mining = true;
        const int px = world_to_tile(g_player.pos.x), pz = world_to_tile(g_player.pos.y);
        int best_x = -1, best_z = -1, best = 1 << 20;
        for (int dz = -9; dz <= 9; ++dz)
            for (int dx = -9; dx <= 9; ++dx) {
                const Block ground = g_world->get_ground(px + dx, pz + dz);
                if ((ground != Block::Ice && ground != Block::Snow) || dx * dx + dz * dz >= best || !walkable(*g_world, px + dx, pz + dz)) continue;
                best = dx * dx + dz * dz;
                best_x = px + dx;
                best_z = pz + dz;
            }
        REQUIRE(best_x >= 0);
        if (best > 2) return walk({(int16_t)best_x, (int16_t)best_z});
        stop();
        g_world->set_ground(best_x, best_z, Block::Dirt);
        spawn_item_drop(Block::Ice, (float)best_x, (float)best_z, terrain_rest_y(*g_world, (float)best_x, (float)best_z) + 0.3f);
        for (int i = 0; i < 50; ++i) frame();
    }

    void play_one_frame() {
        const Step* step = current_step();
        if (!step) {
            release();
            frame();
            return;
        }
        if (step->kind != StepKind::Collect) m_mining = false;
        // Traje no fim: volta para a base, como o jogo ensina.
        if (g_player_oxygen < 25.0f && base_powered() && step->kind != StepKind::Kill) m_refilling = true;
        if (g_player_oxygen > 90.0f || step->kind == StepKind::Kill) m_refilling = false;
        if (m_refilling) return walk(site(nearest_air()));
        // Agua so' ha' na base. Quem esta' lutando, fugindo ou guardando alguma coisa bebe depois.
        const bool errand = step->kind == StepKind::GoTo || step->kind == StepKind::Interact || step->kind == StepKind::Collect;
        m_drinking = errand && base_powered() && g_player_water < (m_drinking ? 80.0f : 20.0f);
        if (m_drinking) return walk(site(Site::Base));
        switch (step->kind) {
            case StepKind::Scene:
            case StepKind::Credits:
                simulate_key(KEY_SPACE, !watches && !g_run.release_skip);      // solta entre uma cena e a seguinte
                frame();
                if (watches) break;
                simulate_key(KEY_SPACE, current_step() == step);
                break;
            case StepKind::Interact:
                if (step->ordered) obelisks();
                else if (threatened()) fight();
                else use(objective_site());
                break;
            case StepKind::GoTo:
                if (step->by_scanner && objective_site() == Site::None) {
                    stop();
                    press(KEY_T);
                    break;
                }
                [[fallthrough]];
            case StepKind::Drive:
                // A Sementeira esta' de porta fechada: o caminho e' ate' a arena. Sem destino, e' sair de perto.
                if (step->site == Site::Seeder) walk(arena());
                else walk(site(step->site == Site::None ? Site::Panel : step->site));
                break;
            case StepKind::Boss:
                if (progress().mission == kPlantMission) duel();
                else fight();
                break;
            case StepKind::Defend:
                if (defending_beacon()) guard(site(last_beacon()));
                else fight();
                break;
            case StepKind::Collect: gather(*step); break;
            case StepKind::Build: build(); break;
            case StepKind::Choose:
                stop();
                simulate_key(choice ? KEY_TWO : KEY_ONE, true);
                frame();
                if (current_step() != step) release();
                break;
            case StepKind::Protect: guard(site(step->site)); break;
            case StepKind::Escape: walk(site(Site::Panel)); break;
            default: fight(); break;
        }
    }

    // Fica ao lado do objeto; quem aparecer leva tiro.
    void guard(SitePos object) {
        const Creature* target = nearest_target();
        if (target && std::hypot(target->x - g_player.pos.x, target->z - g_player.pos.y) < 40.0f && distance_to(object) < 45.0f) return fight();
        if (distance_to(object) > 7.0f) return walk(object);
        stop();
        frame();
    }

    // Quem enche o traje mais perto: a base, o posto ou um farol aceso.
    Site nearest_air() const {
        std::vector<Site> sources{Site::Base};
        if (progress().mission >= 5) sources.push_back(Site::Vesper);
        for (int i = 0; i < kBeacons; ++i)
            if (beacon_lit(i)) sources.push_back(beacon_site(i));
        return *std::min_element(sources.begin(), sources.end(), [](Site a, Site b) { return distance_to(site(a)) < distance_to(site(b)); });
    }

    // Visita no meio de uma tarefa: primeiro ela.
    static bool threatened() {
        const Creature* target = nearest_target();
        return target && std::hypot(target->x - g_player.pos.x, target->z - g_player.pos.y) < 26.0f;
    }

    static SitePos arena() {
        const Vec2 middle = arena_center();
        return {(int16_t)std::lround(middle.x), (int16_t)std::lround(middle.y)};
    }

    // A luta com o Guardiao: anda em volta a uns 12 m, pula a onda do pisao, corre do feixe (ou se abriga atras de uma
    // petala que esteja perto) e atira no nucleo quando ele abre.
    void duel() {
        const Creature* boss = nullptr;
        const Creature* caller = nullptr;
        float nearest = 7.0f;
        for (const Creature& c : g_creatures) {
            const float away = std::hypot(c.x - g_player.pos.x, c.z - g_player.pos.y);
            if (c.type == EnemyType::Guardian) boss = &c;
            else if (away < nearest) { nearest = away; caller = &c; }
        }
        if (!boss) {
            if (distance_to(arena()) > 16.0f) return walk(arena());
            stop();
            frame();
            return;
        }
        if (distance_to(arena()) > 34.0f) return walk(arena());     // voltou do ponto de controle
        using creatures::Act;
        using Stage = creatures::Attack::Stage;
        const creatures::Attack& attack = boss->attack;
        const BossStatus status = boss_state();
        const float dx = g_player.pos.x - boss->x, dz = g_player.pos.y - boss->z, d = std::max(0.1f, std::hypot(dx, dz)), ux = dx / d, uz = dz / d;
        if (std::fmod(played, 11.0f) < kDt) m_side = -m_side;
        const bool rush = attack.act == Act::Rush && attack.stage != Stage::Rest, beam = attack.act == Act::Beam && attack.stage != Stage::Rest;
        const float out = rush ? 0.0f : 0.5f * (12.0f - d), along = m_side * (rush || beam ? 4.8f : 3.4f);
        Vec2 way{ux * out - uz * along, uz * out + ux * along};
        const float cx = g_player.pos.x - status.x, cz = g_player.pos.y - status.z, from_center = std::max(0.1f, std::hypot(cx, cz));
        if (from_center > 24.0f) way = {way.x - 4.0f * cx / from_center, way.y - 4.0f * cz / from_center};
        if (Vec2 shelter{}; beam && find_shelter(*boss, shelter)) way = {shelter.x - g_player.pos.x, shelter.y - g_player.pos.y};
        look_toward(g_player.pos.x + way.x, g_player.pos.y + way.y);
        simulate_key(KEY_W, std::hypot(way.x, way.y) > 0.5f);
        // Pula a cada pisao, com um atraso humano: a onda anda a 9 m/s.
        if (attack.act == Act::Stomp && attack.stage == Stage::Hit && m_wave <= 0.0f) m_wave = kDt;
        if (m_wave > 0.0f) m_wave += kDt;
        const float due = 0.15f + 0.09f * d;
        simulate_key(KEY_SPACE, m_wave > due);
        if (m_wave > due + 0.25f) m_wave = 0.0f;
        if (caller) shoot(*caller);
        else if (status.stage == BossStage::Fighting && boss->body.ready()) shoot_at(boss->body.at(status.core_open ? boss->body.rig()->core : boss->body.rig()->hit).position);
        frame();
    }

    // Atras da petala em pe' mais perto, do lado contrario ao dele.
    static bool find_shelter(const Creature& boss, Vec2& out) {
        float best = 12.0f;
        for (int i = 0; i < kPetals; ++i) {
            if (g_progress.petals >> i & 1u) continue;
            const Petal petal = arena_petal(i);
            const float bx = petal.x - boss.x, bz = petal.z - boss.z, b = std::max(0.1f, std::hypot(bx, bz));
            const Vec2 behind{petal.x + 2.0f * bx / b, petal.z + 2.0f * bz / b};
            const float away = std::hypot(behind.x - g_player.pos.x, behind.y - g_player.pos.y);
            if (b < 6.0f || away >= best) continue;
            best = away;
            out = behind;
        }
        return best < 12.0f;
    }

    int choice = 0;
    bool watches = false;          // assiste 'as cenas e aos creditos em vez de pular
    bool wrong_first = false;      // na missao 8, erra um obelisco antes de acertar

    void obelisks() {
        Site want = next_obelisk();
        if (wrong_first && progress().count == 1)      // acertou um: agora erra
            for (int i = 0; i < 3; ++i)
                if (const Site s = (Site)((int)Site::Obelisk1 + i); !site_used(s) && s != next_obelisk()) want = s;
        const bool wrong = want != next_obelisk();
        use(want);
        if (!wrong || progress().count != 0) return;
        for (int i = 0; i < 3; ++i) CHECK(!site_used((Site)((int)Site::Obelisk1 + i)));
        wrong_first = false;
        release();
    }

    // Joga ate' chegar a esta missao e etapa (ou ao jogo livre). Falha se levar mais que o limite.
    void play_until(int mission, int step, float limit = 700.0f) {
        const float end = played + limit;
        int seen = -1;
        float entered = played;
        std::string spent;              // na falha diz onde o tempo foi embora
        auto close_step = [&](const char* note) {
            if (seen >= 0) spent += " " + std::to_string(seen / 100 + 1) + "." + std::to_string(seen % 100 + 1) + "=" + std::to_string((int)std::lround(played - entered)) + "s" + note;
            entered = played;
        };
        while (story() && (progress().mission < mission || (progress().mission == mission && (progress().step < step || !current_step())))) {
            const int now = progress().mission * 100 + progress().step;
            if (now != seen && std::getenv("CAMPANHA_DIARIO"))
                std::printf("      %6.1f s  missao %d etapa %d  hp %d  o2 %.0f  hora %.3f\n", played, progress().mission + 1,
                            progress().step + 1, g_player.hp, g_player_oxygen, std::fmod(g_day_time, kDayLength) / kDayLength);
            if (now != seen) {
                release();
                close_step("");
            }
            seen = now;
            if (std::getenv("CAMPANHA_DIARIO") && played - entered > 60.0f && std::fmod(played, 20.0f) < kDt) tell_where();
            play_one_frame();
            if (played <= end) continue;
            close_step(" (travada)");
            CASE("travou na missao " << progress().mission + 1 << " etapa " << progress().step + 1 << ", jogador em "
                 << g_player.pos.x << "," << g_player.pos.y << " base " << g_base_x << "," << g_base_y << " alvo "
                 << (int)objective_site() << " a " << distance_to(site(objective_site())) << " m; tempo por etapa (missao.etapa):" << spent
                 << "; mortes " << deaths);
            print_surroundings();
            REQUIRE(played <= end);
        }
        release();
    }

    static void tell_chasers() {
        for (const Creature& c : g_creatures)
            if (c.state == Creature::State::Chasing) std::printf(" %d a %.0f m", (int)c.type, std::hypot(c.x - g_player.pos.x, c.z - g_player.pos.y));
    }

    // Etapa demorada: o que ele esta' fazendo.
    void tell_where() const {
        const Creature* target = nearest_target();
        std::printf("      %6.1f s  em %.1f,%.1f (y %.1f)  alvo a %.1f m  o2 %.0f%s  parado ha %.1f s", played, g_player.pos.x, g_player.pos.y, g_player.pos_y,
                    distance_to(site(objective_site())), g_player_oxygen, m_refilling ? " (reabastecendo)" : "", m_stuck);
        if (target) std::printf("  criatura %d a %.1f m, vida %d", (int)target->type, std::hypot(target->x - g_player.pos.x, target->z - g_player.pos.y), target->hp);
        std::printf("  sem gravar ha %.0f s", g_run.since_save);
        if (g_run.since_save > 60.0f) {
            std::printf(" (pedido %d, hp %d, chao %d, ato III calmo %d, calor %.2f, pavio %.1f, erupcao %.1f; perseguindo:", g_run.save_pending, g_player.hp,
                        g_player.on_ground, act_three_calm(), g_run.heat, g_progress.fuse, g_progress.eruption);
            tell_chasers();
            std::printf(")");
        }
        std::printf("\n");
    }

    // walk_from() que tambem contorna os objetos da campanha, como quem os ve'. Os que estao em cima do alvo nao
    // contam: para-se ao alcance da mao.
    static WalkField path_around(SitePos to) {
        const World& w = *g_world;
        std::vector<uint8_t> blocked((size_t)w.w * w.h, 0);
        for (const Obstacle& o : obstacles()) {
            const float reach = o.radius + 0.45f;
            for (int z = (int)std::floor(o.z - reach); z <= (int)std::ceil(o.z + reach); ++z)
                for (int x = (int)std::floor(o.x - reach); x <= (int)std::ceil(o.x + reach); ++x)
                    if (w.in_bounds(x, z) && std::hypot(o.x - (float)x, o.z - (float)z) < reach && std::hypot((float)(x - to.x), (float)(z - to.z)) > 2.0f)
                        blocked[(size_t)z * w.w + x] = 1;
        }
        WalkField field;
        field.w = w.w;
        field.h = w.h;
        field.steps.assign((size_t)w.w * w.h, WalkField::kFar);
        std::vector<int> frontier = {to.z * w.w + to.x}, next;
        field.steps[(size_t)frontier[0]] = 0;
        for (uint16_t distance = 1; !frontier.empty() && distance < WalkField::kFar; ++distance) {
            next.clear();
            for (const int cell : frontier)
                for (const auto& [dx, dz] : {std::pair{1, 0}, {-1, 0}, {0, 1}, {0, -1}}) {
                    const int cx = cell % w.w, cz = cell / w.w, nx = cx + dx, nz = cz + dz;
                    if (!w.in_bounds(nx, nz)) continue;
                    const int neighbor = nz * w.w + nx;
                    if (field.steps[(size_t)neighbor] != WalkField::kFar || blocked[(size_t)neighbor] || !can_step(w, cx, cz, nx, nz)) continue;
                    field.steps[(size_t)neighbor] = distance;
                    next.push_back(neighbor);
                }
            frontier.swap(next);
        }
        return field;
    }

    bool clear_line(float x, float z) const {
        const float dx = x - g_player.pos.x, dz = z - g_player.pos.y, length = std::hypot(dx, dz);
        for (float t = 0.0f; t < length; t += 0.25f)
            for (const float side : {-0.35f, 0.35f}) {
                const float px = g_player.pos.x + (dx * t - dz * side) / length, pz = g_player.pos.y + (dz * t + dx * side) / length;
                if (m_field.at(world_to_tile(px), world_to_tile(pz)) == WalkField::kFar) return false;
            }
        return true;
    }

    // Relevo e distancia ao alvo em volta do robo parado, para achar o que o prendeu.
    void print_surroundings() const {
        const int px = world_to_tile(g_player.pos.x), pz = world_to_tile(g_player.pos.y);
        for (int dz = -4; dz <= 4; ++dz) {
            for (int dx = -4; dx <= 4; ++dx) {
                const bool solid = get_block_height(object_block_at(*g_world, px + dx, pz + dz)) > 0.0f;
                std::printf(" %4d%c%-5d", (int)g_world->height_at(px + dx, pz + dz), solid ? '#' : ' ', (int)m_field.at(px + dx, pz + dz));
            }
            std::printf("\n");
        }
        std::printf("altura %.2f no chao %d arma %d hp %d criaturas %d\n", g_player.pos_y, g_player.on_ground, (int)g_selected, g_player.hp, (int)g_creatures.size());
    }

private:
    WalkField m_field;
    SitePos m_path_to;
    Vec2 m_last{};
    Vec2 m_mark{};
    float m_walked = -10.0f, m_checked = 0.0f, m_shake = 0.0f, m_shake_to = 0.0f;
    int m_target_hp = 0;
    float m_hurt_at = 0.0f;
    float m_stuck = 0.0f, m_side = 1.0f, m_wave = 0.0f;
    bool m_mining = false, m_refilling = false, m_drinking = false;
};

void reopen(const char* name) {
    const std::string path = test_data_dir() + name + ".tf3d";
    REQUIRE(save_game(path.c_str()));
    REQUIRE(load_game(path.c_str()));
}

Creature* spawn_mission_creature(EnemyType type) {
    Creature c = make_creature(type, g_player.pos.x + 10.0f, g_player.pos.y);
    c.mission = true;
    g_creatures.push_back(c);
    return &g_creatures.back();
}

}  // namespace
