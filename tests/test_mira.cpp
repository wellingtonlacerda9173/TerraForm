// A mira da pistola, no jogo inteiro e pelos botões, com mouse e com controle: o foco no alvo e o tiro carregado.

#include "test_framework.h"

#include "actions.h"
#include "aim_camera.h"
#include "anim/spring.h"
#include "camera.h"
#include "creatures.h"
#include "game_clock.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "math_core.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "target_focus.h"
#include "win32_platform.h"
#include "world.h"
#include "world_slots.h"

#include <algorithm>
#include <cmath>

extern GameSettings g_settings;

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
    if (hands == Hands::Pad) {
        for (const float stick : {0.0f, 0.5f, 0.0f}) {
            simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_X, stick);
            frame();
        }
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
    push_view(Hands::Mouse, 0.0f, -1.0f, false);
    for (int i = 0; i < 20; ++i) push_view(Hands::Mouse, 0.0f, -1.0f, false);
    CHECK(!target_focus_mark()->weak);                  // na pata, não
}
