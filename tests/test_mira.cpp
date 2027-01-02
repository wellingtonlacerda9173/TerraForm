// A mira da pistola, no jogo inteiro e pelos botões, com mouse e com controle: o foco no alvo e o tiro carregado.

#include "test_framework.h"

#include "actions.h"
#include "aim_camera.h"
#include "anim/spring.h"
#include "camera.h"
#include "campaign/death.h"
#include "config_types.h"
#include "creatures.h"
#include "game_clock.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "loose_objects.h"
#include "math_core.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "rumble.h"
#include "target_focus.h"
#include "vehicle/rover.h"
#include "win32_platform.h"
#include "world.h"
#include "world_slots.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>

extern GameSettings g_settings;
extern MiniMapRuntime g_minimap;
extern bool g_show_build_menu;
extern float g_player_oxygen;

namespace {

constexpr float kDt = 1.0f/60.0f;
constexpr int kFieldX = 420, kFieldZ = 420, kGround = 40;
constexpr float kFrozen = 1.0e6f;

enum class Hands { Mouse, Pad };
constexpr Hands kBoth[] = {Hands::Mouse, Hands::Pad};
const char* name_of(Hands hands) { return hands == Hands::Pad ? "controle" : "mouse"; }

void frame() {
    game_clock_advance();
    update_game(kDt);
}
void frames(float seconds) { for (int i = 0; i < (int)std::lround(seconds/kDt); ++i) frame(); }

void hold_aim(Hands hands, bool down = true) {
    if (hands == Hands::Pad) simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_TRIGGER, down ? 1.0f : 0.0f);
    else simulate_mouse_button(MOUSE_BUTTON_RIGHT, down);
}

void hold_trigger(Hands hands, bool down = true) {
    if (hands == Hands::Pad) simulate_pad_axis(0, GAMEPAD_AXIS_RIGHT_TRIGGER, down ? 1.0f : 0.0f);
    else simulate_mouse_button(MOUSE_BUTTON_LEFT, down);
}

// Giro pedido: x para a direita e y para cima. `strong` é o safanão; sem ele, um ajuste.
void push_view(Hands hands, float x, float y, bool strong) {
    if (hands == Hands::Pad) {
        const float reach = strong ? 1.0f : 0.6f;
        simulate_pad_axis(0, GAMEPAD_AXIS_RIGHT_X, reach*x);
        simulate_pad_axis(0, GAMEPAD_AXIS_RIGHT_Y, -reach*y);
        frames(strong ? 0.05f : 0.1f);
        simulate_pad_axis(0, GAMEPAD_AXIS_RIGHT_X, 0.0f);
        simulate_pad_axis(0, GAMEPAD_AXIS_RIGHT_Y, 0.0f);
    } else {
        const float pixels = strong ? 90.0f : 4.0f;
        simulate_mouse_motion(pixels*x, -pixels*y);
        frames(strong ? 0.05f : 0.1f);
        simulate_mouse_motion(0.0f, 0.0f);
    }
    frame();
}

// Planície longe da base, olhando para -z, com a pistola na mão e nenhuma criatura solta.
void start(Hands hands) {
    for (const Hands either : kBoth) {
        hold_aim(either, false);
        hold_trigger(either, false);
    }
    g_settings = GameSettings{};
    World plain(512, 512, 7, false);
    for (int z = 0; z < plain.h; ++z)
        for (int x = 0; x < plain.w; ++x) plain.set_height(x, z, kGround);
    start_world_from_copy(plain);
    creatures_set_wild_spawns(false);
    stand_player_at(*g_world, tile_center(kFieldX), tile_center(kFieldZ));
    reset_player_physics_runtime(true);
    g_camera.yaw = 0.0f;
    g_camera.pitch = 6.0f;
    g_inventory[(int)Block::LaserPistol] = 1;
    g_selected = Block::LaserPistol;
    // Vale o último aparelho usado: um toque em algo que aqui não faz nada.
    for (const bool touched : {false, true, false}) {
        if (hands == Hands::Pad) simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_X, touched ? 0.5f : 0.0f);
        else simulate_key(KEY_LEFT_CONTROL, touched);
        frame();
    }
    frames(0.5f);
    REQUIRE(uses_pad() == (hands == Hands::Pad));
}

// Parada onde foi posta: quem a move é o teste.
uint32_t add_creature(float ahead, float right, EnemyType type = EnemyType::Stalker) {
    g_creatures.push_back(make_creature(type, g_player.pos.x + right, g_player.pos.y - ahead));
    g_creatures.back().stun = kFrozen;
    return g_creatures.back().id;
}

Creature& creature(uint32_t id) {
    const auto found = std::find_if(g_creatures.begin(), g_creatures.end(), [id](const Creature& c) { return c.id == id; });
    REQUIRE(found != g_creatures.end());
    return *found;
}

Vec3 chest_of(const Creature& c) {
    if (!c.body.ready()) return {c.x, c.y + 0.5f*enemy_archetype(c.type).scale, c.z};
    const Vector3 at = c.body.at(c.body.rig()->hit).position;
    return {at.x, at.y, at.z};
}

// Graus entre o centro da tela e um ponto.
float off_center(const Vec3& point) {
    const Vec3 to = vec3_normalize(vec3_sub(point, g_camera.position)), view = vec3_normalize(vec3_sub(g_camera.target, g_camera.position));
    return std::acos(std::clamp(vec3_dot(to, view), -1.0f, 1.0f))*RAD2DEG;
}
float off_center(uint32_t id) { return off_center(chest_of(creature(id))); }

bool focused_on(uint32_t id) {
    const std::optional<FocusMark> mark = target_focus_mark();
    return mark && vec3_length(vec3_sub(mark->at, chest_of(creature(id)))) < 0.6f;
}

// Um paredão entre o jogador e o que está a mais de 4 m à frente dele.
void wall(bool up) {
    for (int x = kFieldX - 12; x <= kFieldX + 12; ++x)
        for (int z = kFieldZ - 6; z <= kFieldZ - 4; ++z) g_world->set_height(x, z, (int16_t)(up ? kGround + 24 : kGround));
}

}  // namespace

// ============================================================================ foco no alvo

TEST(mira, mirar_gira_ate_a_criatura_e_fecha_a_vista) {
    for (const Hands hands : kBoth) {
        CASE(name_of(hands));
        start(hands);
        const float open = camera_fov();
        const uint32_t beast = add_creature(15.0f, 4.0f);
        frame();
        REQUIRE(off_center(beast) > 8.0f);
        hold_aim(hands);
        frames(0.25f);
        CHECK(target_focus_held());
        CHECK_LE(off_center(beast), 1.5f);
        frames(0.25f);
        CHECK_LE(off_center(beast), 0.3f);
        CHECK_NEAR(camera_fov()/open, 0.75f, 0.01f);

        const float yaw = g_camera.yaw;
        hold_aim(hands, false);
        frames(1.0f);
        CHECK(!target_focus_held());
        CHECK_NEAR(camera_fov(), open, 1e-3f);
        CHECK_NEAR(anim::angle_delta(yaw, g_camera.yaw), 0.0f, 0.1f);     // a vista fica onde estava
    }
}

TEST(mira, foca_so_quem_esta_a_vista_perto_da_mira_e_ate_40_metros) {
    struct Case { const char* name; float ahead, right; bool walled, focuses; };
    for (const Case& c : {Case{"a frente", 20.0f, 0.0f, false, true}, {"a 15 graus", 20.0f, 5.4f, false, true}, {"a 30 graus", 20.0f, 11.5f, false, false},
                          {"a 38 m", 38.0f, 0.0f, false, true}, {"a 42 m", 42.0f, 0.0f, false, false}, {"atras do paredao", 20.0f, 0.0f, true, false}}) {
        CASE(c.name);
        start(Hands::Mouse);
        add_creature(c.ahead, c.right);
        wall(c.walled);
        frame();
        hold_aim(Hands::Mouse);
        frames(0.1f);
        CHECK_EQ(target_focus_held(), c.focuses);
        CHECK(aim_camera_active());             // sem criatura, só aproxima
    }
}

TEST(mira, entre_duas_criaturas_foca_a_mais_perto_da_mira) {
    for (const Hands hands : kBoth) {
        CASE(name_of(hands));
        start(hands);
        const uint32_t beside = add_creature(8.0f, 2.6f), ahead = add_creature(25.0f, -1.0f);
        frame();
        hold_aim(hands);
        frames(0.5f);
        CHECK(focused_on(ahead));
        CHECK(!focused_on(beside));
    }
}

TEST(mira, no_forte_a_vista_acompanha_e_nos_outros_nao) {
    for (const Hands hands : kBoth) {
        for (const int level : {0, 1, 2}) {
            CASE(name_of(hands) << ", nivel " << level);
            start(hands);
            g_settings.target_focus = level;
            const uint32_t beast = add_creature(12.0f, 2.0f);
            frame();
            const float before = off_center(beast);
            hold_aim(hands);
            frames(0.5f);
            if (level == 0) CHECK_GE(off_center(beast), 0.5f*before);
            else CHECK_LE(off_center(beast), 1.0f);

            // 5 m/s de lado, a passo de Rastejador, com o jogador parado.
            float worst = 0.0f;
            for (int i = 0; i < 60; ++i) {
                creature(beast).x -= 5.0f*kDt;
                frame();
                worst = std::max(worst, off_center(beast));
            }
            if (level == 2) CHECK_LE(worst, 0.5f);
            else CHECK_GE(worst, 10.0f);
        }
    }
}

TEST(mira, movimento_pequeno_ajusta_o_ponto_dentro_do_alvo) {
    for (const Hands hands : kBoth) {
        CASE(name_of(hands));
        start(hands);
        const uint32_t beast = add_creature(8.0f, 0.0f);
        add_creature(8.0f, 6.0f);
        frame();
        hold_aim(hands);
        frames(0.5f);
        REQUIRE(focused_on(beast));
        const float pitch = g_camera.pitch;
        push_view(hands, 0.0f, 1.0f, false);
        frames(0.3f);
        CHECK(focused_on(beast));
        CHECK_LE(g_camera.pitch, pitch - 0.5f);         // subiu, e ficou onde o jogador deixou
        const float raised = g_camera.pitch;
        frames(0.5f);
        CHECK_NEAR(g_camera.pitch, raised, 0.2f);

        // Insistir não tira a mira do corpo.
        for (int i = 0; i < 20; ++i) push_view(hands, 0.0f, 1.0f, false);
        CHECK(focused_on(beast));
        const Creature& c = creature(beast);
        const float away = std::hypot(c.x - g_camera.position.x, c.z - g_camera.position.z);
        const float aimed = g_camera.position.y - std::tan(g_camera.pitch*DEG2RAD)*away;
        CHECK_GE(aimed, c.y);
        CHECK_LE(aimed, c.y + 1.2f*(c.body.ready() ? c.body.rig()->height : enemy_archetype(c.type).scale));
    }
}

TEST(mira, movimento_forte_troca_para_a_proxima_daquele_lado) {
    for (const Hands hands : kBoth) {
        CASE(name_of(hands));
        start(hands);
        const uint32_t left = add_creature(14.0f, -6.0f), middle = add_creature(14.0f, 0.0f), right = add_creature(14.0f, 5.0f),
                       far_right = add_creature(14.0f, 11.0f);
        frame();
        hold_aim(hands);
        frames(0.5f);
        REQUIRE(focused_on(middle));
        push_view(hands, 1.0f, 0.0f, false);
        frames(0.4f);
        CHECK(focused_on(middle));
        push_view(hands, 1.0f, 0.0f, true);
        frames(0.4f);
        CHECK(focused_on(right));
        CHECK_LE(off_center(right), 1.0f);
        push_view(hands, 1.0f, 0.0f, true);
        frames(0.4f);
        CHECK(focused_on(far_right));
        push_view(hands, 1.0f, 0.0f, true);             // ninguém além dela: fica
        frames(0.4f);
        CHECK(focused_on(far_right));
        for (const uint32_t next : {right, middle, left}) {
            push_view(hands, -1.0f, 0.0f, true);
            frames(0.4f);
            CHECK(focused_on(next));
        }
    }
}

TEST(mira, solta_quem_some_atras_de_um_obstaculo_ou_vai_longe) {
    start(Hands::Mouse);
    const uint32_t beast = add_creature(14.0f, 0.0f);
    frame();
    hold_aim(Hands::Mouse);
    frames(0.5f);
    REQUIRE(focused_on(beast));
    wall(true);
    frames(0.4f);
    CHECK(target_focus_held());                         // passou atrás de uma pedra: ainda é ela
    wall(false);
    frames(0.5f);
    CHECK(target_focus_held());
    wall(true);
    frames(0.7f);
    CHECK(!target_focus_held());
    wall(false);
    frames(0.5f);
    CHECK(!target_focus_held());                        // quem soltou só volta a focar mirando de novo

    hold_aim(Hands::Mouse, false);
    frames(0.5f);
    hold_aim(Hands::Mouse);
    frames(0.5f);
    REQUIRE(focused_on(beast));
    creature(beast).z = g_player.pos.y - 44.0f;
    frames(0.2f);
    CHECK(target_focus_held());
    creature(beast).z = g_player.pos.y - 47.0f;
    frames(0.2f);
    CHECK(!target_focus_held());
}

TEST(mira, morto_o_alvo_passa_para_a_proxima_ali_perto) {
    for (const Hands hands : kBoth) {
        for (const float right : {2.0f, 8.0f}) {
            CASE(name_of(hands) << ", a outra a " << right << " m");
            start(hands);
            const uint32_t first = add_creature(14.0f, 0.0f), other = add_creature(14.0f, right);
            frame();
            hold_aim(hands);
            frames(0.5f);
            REQUIRE(focused_on(first));
            g_creatures.erase(std::find_if(g_creatures.begin(), g_creatures.end(), [&](const Creature& c) { return c.id == first; }));
            frames(0.15f);
            CHECK(!target_focus_held());                // um respiro antes de trocar
            frames(0.6f);
            CHECK_EQ(target_focus_held(), right < 3.0f);
            if (right < 3.0f) CHECK_LE(off_center(other), 1.0f);
        }
    }
}

TEST(mira, a_marca_diz_quando_a_mira_esta_no_ponto_fraco) {
    start(Hands::Mouse);
    const uint32_t beast = add_creature(7.0f, 0.0f, EnemyType::Brute);
    creature(beast).yaw = -0.5f*PI;                     // de costas para o jogador: o núcleo fica atrás
    frame();
    if (!creature(beast).body.ready()) SKIP("sem os modelos das criaturas");
    hold_aim(Hands::Mouse);
    frames(0.5f);
    REQUIRE(target_focus_held());
    bool away = false, on = false;
    for (int i = 0; i < 240 && !on; ++i) {
        const Creature& c = creature(beast);
        const Vector3 core = c.body.at(c.body.rig()->core).position;
        const Vec3 to = vec3_sub({core.x, core.y, core.z}, g_camera.position);
        const float yaw = anim::angle_delta(g_camera.yaw, std::atan2(-to.x, -to.z)*RAD2DEG);
        const float pitch = std::asin(-to.y/vec3_length(to))*RAD2DEG - g_camera.pitch;
        simulate_mouse_motion(-2.0f*yaw, 2.0f*pitch);
        frame();
        const bool weak = target_focus_mark()->weak;
        away = away || !weak;
        on = weak && off_center({core.x, core.y, core.z}) < 1.0f;
    }
    CHECK(on);
    simulate_mouse_motion(0.0f, 0.0f);
    for (int i = 0; i < 20; ++i) push_view(Hands::Mouse, 0.0f, -1.0f, false);
    CHECK(!target_focus_mark()->weak);                  // na pata, não
}

// ============================================================================ tiro carregado

namespace {

constexpr int kSturdy = 10'000'000;

// Um ninho não tem defesa nem ponto fraco: a vida que ele perde é o dano puro. Fica com a mira nele.
CreatureNest& aim_at_nest(Hands hands, int pistol) {
    start(hands);
    g_inventory[(int)Block::LaserPistol] = pistol;
    g_creature_nests.clear();
    creatures_spawn_nest(creatures_new_group(), g_player.pos.x, g_player.pos.y - 9.0f, kSturdy);
    hold_aim(hands);
    for (int i = 0; i < 40; ++i) {
        const CreatureNest& nest = g_creature_nests.front();
        const Vec3 to = vec3_sub({nest.x, nest.y + 0.5f, nest.z}, g_camera.position);
        g_camera.yaw = std::atan2(-to.x, -to.z)*RAD2DEG;
        g_camera.pitch = std::asin(-to.y/vec3_length(to))*RAD2DEG;
        frame();
    }
    return g_creature_nests.front();
}

// Um quadro; devolve a vida que o ninho perdeu nele.
int shot(const CreatureNest& nest) {
    const int before = nest.hp;
    frame();
    return before - nest.hp;
}

// Dano por segundo em regime, do primeiro tiro ao último: `charge` 0 clica o mais depressa possível; senão, segura até
// essa carga, solta e aperta de novo.
float damage_per_second(Hands hands, int pistol, float charge) {
    CreatureNest& nest = aim_at_nest(hands, pistol);
    const int shots = charge > 0.0f ? 21 : 61;          // ímpar: carregando, o último também é o do aperto
    int seen = 0, first = 0, total = 0;
    for (int i = 0; i < 60*60; ++i) {
        hold_trigger(hands, charge > 0.0f ? laser_charge() < charge : i % 2 == 0);
        const int lost = shot(nest);
        if (lost == 0) continue;
        if (seen++ == 0) first = i;
        if (seen == shots) return (float)total/((float)(i - first)*kDt);
        total += lost;
    }
    REQUIRE(false);
    return 0.0f;
}

}  // namespace

TEST(mira, apertar_dispara_na_hora_e_segurar_nao_repete) {
    for (const Hands hands : kBoth) {
        CASE(name_of(hands));
        const CreatureNest& nest = aim_at_nest(hands, 1);
        hold_trigger(hands);
        CHECK_EQ(shot(nest), 10);                       // no mesmo quadro
        int more = 0;
        for (int i = 0; i < 300; ++i) more += shot(nest);
        CHECK_EQ(more, 0);
        CHECK_EQ(laser_charge(), 1.0f);                 // cheia, espera quanto for preciso
        hold_trigger(hands, false);
        CHECK_GE(shot(nest), 30);
        CHECK_EQ(laser_charge(), 0.0f);
        for (int i = 0; i < 60; ++i) more += shot(nest);
        CHECK_EQ(more, 0);
    }
}

TEST(mira, clique_durante_a_recarga_nao_se_perde) {
    const CreatureNest& nest = aim_at_nest(Hands::Mouse, 1);
    int hits = 0;
    for (const int i : {0, 1, 2, 3}) {
        hold_trigger(Hands::Mouse, i % 2 == 0);
        hits += shot(nest) > 0;
    }
    CHECK_EQ(hits, 1);
    for (int i = 0; i < 60; ++i) hits += shot(nest) > 0;
    CHECK_EQ(hits, 2);
}

TEST(mira, soltar_cedo_nao_dispara_e_a_forca_segue_a_carga) {
    for (const Hands hands : kBoth) {
        int weaker = 10;
        for (const float seconds : {0.10f, 0.25f, 0.50f, 0.60f, 0.85f, 1.15f}) {
            CASE(name_of(hands) << ", " << seconds << " s");
            const CreatureNest& nest = aim_at_nest(hands, 1);
            hold_trigger(hands);
            CHECK_EQ(shot(nest), 10);
            frames(seconds);
            hold_trigger(hands, false);
            const int dealt = shot(nest);
            if (seconds < 0.54f) CHECK_EQ(dealt, 0);
            else {
                CHECK_GE(dealt, weaker + 5);
                weaker = dealt;
            }
        }
    }
}

TEST(mira, carregar_rende_o_mesmo_que_clicar_em_cada_nivel) {
    for (int pistol = 1; pistol <= 3; ++pistol) {
        const float clicking = damage_per_second(Hands::Mouse, pistol, 0.0f);
        for (const float charge : {kLeastLaserCharge, 0.65f, 1.0f}) {
            CASE("nivel " << pistol << ", carga " << charge);
            const float charging = damage_per_second(Hands::Mouse, pistol, charge);
            if (std::getenv("MIRA_DIARIO")) std::printf("      nivel %d carga %.2f: clicando %.1f/s, carregando %.1f/s (%.3f)\n", pistol, charge, clicking, charging, charging/clicking);
            CHECK_GE(charging/clicking, 1.0f);
            CHECK_LE(charging/clicking, 1.15f);
        }
    }
    CHECK_NEAR(damage_per_second(Hands::Pad, 2, 1.0f), damage_per_second(Hands::Mouse, 2, 1.0f), 0.5f);
}

TEST(mira, a_defesa_sai_uma_vez_so_do_tiro_carregado) {
    start(Hands::Mouse);
    const uint32_t beast = add_creature(10.0f, 0.0f);   // Espreitador: defesa 2
    creature(beast).hp = creature(beast).max_hp = kSturdy;
    frame();
    hold_aim(Hands::Mouse);
    frames(0.5f);
    REQUIRE(focused_on(beast));
    const int full = creature(beast).hp;
    hold_trigger(Hands::Mouse);
    frame();
    const int clicked = full - creature(beast).hp;
    frames(1.2f);
    REQUIRE(laser_charge() == 1.0f);
    const int before = creature(beast).hp;
    hold_trigger(Hands::Mouse, false);
    frame();
    const float times = (float)(before - creature(beast).hp)/(float)clicked;
    CHECK_GE(clicked, 1);
    CHECK_GE(times, 3.8f);                              // 3,55 vezes o dano puro: o resto é a defesa que não saiu de novo
    CHECK_LE(times, 4.5f);
}

TEST(mira, tiro_carregado_empurra_e_corta_o_golpe_do_pequeno) {
    struct Result { float push, stun; bool attacking; };
    const auto hit = [](EnemyType type, float seconds) {
        start(Hands::Mouse);
        const uint32_t beast = add_creature(9.0f, 0.0f, type);
        frame();
        hold_aim(Hands::Mouse);
        frames(0.5f);
        REQUIRE(focused_on(beast));
        if (seconds > 0.0f) {
            creature(beast).hp = kSturdy;
            hold_trigger(Hands::Mouse);
            frame();
            frames(seconds);
        }
        Creature& c = creature(beast);
        c.hp = c.max_hp = kSturdy;
        c.vel_x = c.vel_z = c.stun = 0.0f;
        c.attack = {};
        c.attack.act = creatures::Act::Shoot;           // no aviso do dardo, que um clique no corpo não corta
        c.attack.wind = 30.0f;
        hold_trigger(Hands::Mouse, seconds == 0.0f);
        for (int i = 0; i < 3 && creature(beast).hp == kSturdy; ++i) frame();
        const Creature& now = creature(beast);
        REQUIRE(now.hp < kSturdy);
        return Result{std::hypot(now.vel_x, now.vel_z), now.stun, now.attack.act != creatures::Act::None};
    };
    const Result click = hit(EnemyType::Stalker, 0.0f), charged = hit(EnemyType::Stalker, 1.2f), heavy = hit(EnemyType::Brute, 1.2f);
    CHECK(click.attacking);
    CHECK(!charged.attacking);
    CHECK_GE(charged.stun, 0.3f);
    CHECK_GE(charged.push, 2.5f*click.push);
    CHECK(heavy.attacking);
    CHECK_LE(heavy.stun, 0.0f);
}

TEST(mira, pedra_solta_leva_a_forca_da_carga) {
    const auto speed = [](float seconds) {
        start(Hands::Mouse);
        hold_aim(Hands::Mouse);
        frames(0.5f);
        const physics::Body rock = loose::spawn(loose::Kind::Crate, {g_player.pos.x, g_player.pos_y, g_player.pos.y - 6.0f}, 0.3f, 0.0f);
        REQUIRE(rock != physics::kNone);
        const auto follow = [rock](float time) {        // com a mira nela
            for (int i = 0; i < (int)std::lround(time/kDt); ++i) {
                const Vec3 to = vec3_sub(physics::pose(rock).position, g_camera.position);
                g_camera.yaw = std::atan2(-to.x, -to.z)*RAD2DEG;
                g_camera.pitch = std::asin(-to.y/vec3_length(to))*RAD2DEG;
                frame();
            }
        };
        follow(2.0f);
        hold_trigger(Hands::Mouse);
        if (seconds > 0.0f) {
            follow(seconds);
            physics::set_velocity(rock, {}, {});
            hold_trigger(Hands::Mouse, false);
        }
        float fastest = 0.0f;
        for (int i = 0; i < 4; ++i) {
            frame();
            fastest = std::max(fastest, vec3_length(physics::velocity(rock)));
        }
        return fastest;
    };
    const float click = speed(0.0f), charged = speed(1.2f);
    CHECK_GE(click, 0.1f);
    CHECK_GE(charged, 2.0f*click);
}

TEST(mira, a_carga_se_perde_ao_fazer_outra_coisa) {
    struct Case { const char* name; void (*begin)(); void (*end)(); };
    const Case cases[] = {
        {"trocar de ferramenta", [] { g_selected = Block::Dirt; }, [] { g_selected = Block::LaserPistol; }},
        {"pausa", [] { g_state = GameState::Paused; }, [] { g_state = GameState::Playing; }},
        {"construcao", [] { g_show_build_menu = true; }, [] { g_show_build_menu = false; }},
        {"mapa", [] { g_minimap.world_map_open = true; }, [] { g_minimap.world_map_open = false; }},
        {"morte", [] { player_died(DeathCause::Creature); }, [] { g_state = GameState::Playing; }},
        {"rover", [] { rover::place_at(g_player.pos.x + 2.4f, g_player.pos.y, 0.0f); REQUIRE(rover::enter()); }, [] { rover::leave(); }},
    };
    for (const Case& c : cases) {
        for (const Hands hands : kBoth) {
            CASE(c.name << ", " << name_of(hands));
            aim_at_nest(hands, 1);
            hold_trigger(hands);
            frames(1.3f);
            REQUIRE(laser_charge() == 1.0f);
            c.begin();
            frames(0.1f);
            CHECK_EQ(laser_charge(), 0.0f);
            c.end();
            g_player.hp = 100;
            g_selected = Block::LaserPistol;
            const float heat = laser_heat();
            frames(0.5f);                               // o botão continua apertado desde antes
            hold_trigger(hands, false);
            frames(0.5f);
            CHECK_LE(laser_heat(), heat);               // não saiu tiro nenhum
            hold_trigger(hands);
            frame();
            CHECK_GE(laser_cooldown_fraction(), 0.5f);  // solto e apertado de novo, vale
        }
    }
}

TEST(mira, debaixo_d_agua_nao_se_carrega) {
    aim_at_nest(Hands::Mouse, 1);
    hold_trigger(Hands::Mouse);
    frames(0.8f);
    REQUIRE(laser_charge() > 0.5f);
    for (int x = kFieldX - 6; x <= kFieldX + 6; ++x)
        for (int z = kFieldZ - 6; z <= kFieldZ + 6; ++z) g_world->set_ground(x, z, Block::Water);
    g_world->sea_level = kGround;
    simulate_key(KEY_LEFT_CONTROL, true);
    for (int i = 0; i < 240 && !g_physics.submerged; ++i) frame();
    REQUIRE(g_physics.submerged);
    frame();
    CHECK_EQ(laser_charge(), 0.0f);
    frames(0.5f);
    CHECK_EQ(laser_charge(), 0.0f);
}

TEST(mira, o_controle_vibra_mais_com_a_carga) {
    aim_at_nest(Hands::Pad, 1);
    hold_trigger(Hands::Pad);
    frames(0.5f);
    const RumbleLevel early = rumble_level();
    frames(0.7f);
    const RumbleLevel full = rumble_level();
    CHECK_GE(early.high, 0.01f);
    CHECK_GE(full.high, 2.0f*early.high);
    CHECK_GE(full.low, early.low);
}

TEST(mira, a_dica_de_carregar_aparece_uma_vez) {
    start(Hands::Mouse);
    while (g_onboarding.tip_timer > 0.0f && g_onboarding.tecla == "{andar}") frame();   // espera a vez dela
    CHECK_EQ(g_onboarding.current_tip, std::string("Segure para carregar o tiro"));
    CHECK_EQ(g_onboarding.tecla, std::string("{usar}"));
    frames(5.5f);
    CHECK(g_onboarding.current_tip.empty());
    g_selected = Block::Dirt;
    frames(0.2f);
    g_selected = Block::LaserPistol;
    frames(0.2f);
    CHECK(g_onboarding.current_tip.empty());
}

// Uma luta de verdade, só com os botões: mirar, apertar, segurar até encher e soltar.
TEST(mira, vence_uma_luta_com_foco_e_tiro_carregado) {
    for (const Hands hands : kBoth) {
        CASE(name_of(hands));
        start(hands);
        for (const float right : {-4.0f, 0.0f, 4.0f}) add_creature(16.0f, right, EnemyType::Crawler);
        for (const float right : {-6.0f, 6.0f}) add_creature(20.0f, right);
        for (Creature& c : g_creatures) c.stun = 0.0f;
        int spent = 0;
        for (; spent < 60*60 && !g_creatures.empty(); ++spent) {
            g_player.hp = 100;
            g_player_oxygen = 100.0f;
            hold_trigger(hands, laser_charge() < 1.0f);
            hold_aim(hands, target_focus_held() || spent % 20 > 3);
            if (!target_focus_held()) {                 // vira para quem está mais perto
                const auto near_by = std::min_element(g_creatures.begin(), g_creatures.end(), [](const Creature& a, const Creature& b) {
                    return std::hypot(a.x - g_player.pos.x, a.z - g_player.pos.y) < std::hypot(b.x - g_player.pos.x, b.z - g_player.pos.y); });
                g_camera.yaw = std::atan2(g_player.pos.x - near_by->x, g_player.pos.y - near_by->z)*RAD2DEG;
                g_camera.pitch = 8.0f;
            }
            frame();
        }
        CHECK(g_creatures.empty());
        if (std::getenv("MIRA_DIARIO")) std::printf("      luta com %s: %.1f s\n", name_of(hands), (float)spent*kDt);
    }
}
