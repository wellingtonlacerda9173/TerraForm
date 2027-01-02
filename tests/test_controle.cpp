// O controle: a camada de ações, o jogo inteiro sem teclado, a roda, a mira sem cursor, a ajuda de mira, ligar e desligar
// no meio da partida, a vibração e os ajustes. Critérios em docs/design/controle-e-cooperativo.md, 1.14.

#include "test_framework.h"

#include "actions.h"
#include "aim_assist.h"
#include "aim_camera.h"
#include "building_interaction.h"
#include "camera.h"
#include "campaign/campaign.h"
#include "campaign/campaign_state.h"
#include "campaign/colony.h"
#include "campaign/death.h"
#include "config_io.h"
#include "config_types.h"
#include "creatures.h"
#include "game_clock.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "items_particles.h"
#include "math_core.h"
#include "minimap.h"
#include "modules_building.h"
#include "physics/physics.h"
#include "player_physics.h"
#include "rare_actions.h"
#include "raylib_platform.h"
#include "rumble.h"
#include "ui/action_text.h"
#include "ui/action_wheel.h"
#include "ui/dial.h"
#include "ui/hud_interno.h"
#include "ui/menu_state.h"
#include "ui_build_menu.h"
#include "ui_menu.h"
#include "user_paths.h"
#include "vehicle/rover.h"
#include "win32_platform.h"
#include "world.h"
#include "world_slots.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>

extern GameSettings g_settings;
extern MiniMapRuntime g_minimap;
extern bool g_show_build_menu, g_quit, g_has_target, g_target_in_range, g_mouse_left_clicked;
extern int g_build_menu_selection, g_target_x, g_target_y, g_base_x, g_base_y;
extern float g_suit_integrity;
extern UnlockProgress g_unlocks;

namespace {

constexpr float kDt = 1.0f/60.0f;
constexpr int kFieldX = 420, kFieldZ = 420;
constexpr const char* kXbox = "Xbox Controller";
constexpr const char* kPlayStation = "PS5 Controller";

void frame() {
    game_clock_advance();
    update_game(kDt);
}
void frames(float seconds) { for (int i = 0; i < (int)std::lround(seconds/kDt); ++i) frame(); }

// O botão desta ação; gatilho é eixo, como no aparelho de verdade.
void hold(Act act, bool down = true, int pad = 0) {
    const int button = act_button(act);
    if (button == GAMEPAD_BUTTON_LEFT_TRIGGER_2) simulate_pad_axis(pad, GAMEPAD_AXIS_LEFT_TRIGGER, down ? 1.0f : 0.0f);
    else if (button == GAMEPAD_BUTTON_RIGHT_TRIGGER_2) simulate_pad_axis(pad, GAMEPAD_AXIS_RIGHT_TRIGGER, down ? 1.0f : 0.0f);
    else simulate_pad_button(pad, button, down);
}
void tap(Act act) {
    hold(act);
    frame();
    hold(act, false);
    frame();
}
// x para a direita e y para cima, como nas perguntas de actions.h.
void left_stick(float x, float y, int pad = 0) {
    simulate_pad_axis(pad, GAMEPAD_AXIS_LEFT_X, x);
    simulate_pad_axis(pad, GAMEPAD_AXIS_LEFT_Y, -y);
}
void right_stick(float x, float y, int pad = 0) {
    simulate_pad_axis(pad, GAMEPAD_AXIS_RIGHT_X, x);
    simulate_pad_axis(pad, GAMEPAD_AXIS_RIGHT_Y, -y);
}
void let_go() {
    for (int button = GAMEPAD_BUTTON_LEFT_FACE_UP; button <= GAMEPAD_BUTTON_RIGHT_THUMB; ++button) simulate_pad_button(0, button, false);
    for (const int axis : {GAMEPAD_AXIS_LEFT_TRIGGER, GAMEPAD_AXIS_RIGHT_TRIGGER}) simulate_pad_axis(0, axis, 0.0f);
    left_stick(0.0f, 0.0f);
    right_stick(0.0f, 0.0f);
}

// Controle ligado e em uso, já solto.
void plug(const char* name = kXbox) {
    g_settings = GameSettings{};
    actions_update(0, kDt);
    simulate_pad(0, true, name);
    actions_update(0, kDt);
    simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_X, 0.5f);
    actions_update(0, kDt);
    left_stick(0.0f, 0.0f);
    actions_update(0, kDt);
    take_pad_news();
    REQUIRE(uses_pad());
}

// Planície longe da base, olhando para -z, com a ferramenta na mão.
void start_field() {
    World plain(512, 512, 7, false);
    for (int z = 0; z < plain.h; ++z)
        for (int x = 0; x < plain.w; ++x) plain.set_height(x, z, 40);
    start_world_from_copy(plain);
    creatures_set_wild_spawns(false);
    stand_player_at(*g_world, tile_center(kFieldX), tile_center(kFieldZ));
    reset_player_physics_runtime(true);
    g_camera.yaw = 0.0f;
    g_camera.pitch = 20.0f;
    g_selected = Block::Dirt;
    frame();                            // o que já estava apertado ao trocar de tela não conta
}

void fill_bag() { for (int& amount : g_inventory) amount = 500; }

Creature& add_creature(float x, float z) {
    g_creatures.push_back(make_creature(EnemyType::Crawler, x, z));
    return g_creatures.back();
}

// Aponta a câmera para um ponto só com o analógico direito, como o jogador.
void steer_view(const Vec3& at) {
    const Vec3 to = vec3_sub(at, g_camera.position), view = vec3_sub(g_camera.target, g_camera.position);
    const auto yaw = [](const Vec3& v) { return std::atan2(-v.x, -v.z)*RAD2DEG; };
    const auto pitch = [](const Vec3& v) { return std::asin(-v.y/vec3_length(v))*RAD2DEG; };
    const auto push = [](float off) {
        constexpr float kGoodEnough = 0.5f;
        return std::fabs(off) < kGoodEnough ? 0.0f : std::copysign(std::min(1.0f, 0.30f + std::fabs(off)/40.0f), off);
    };
    right_stick(push(-std::remainder(yaw(to) - yaw(view), 360.0f)), push(-(pitch(to) - pitch(view))));
}

int focus_of(ui::Tela screen) {
    switch (screen) {
        case ui::Tela::Titulo: return ui::g_menu.foco_titulo;
        case ui::Tela::Pausa: return ui::g_menu.foco_pausa;
        case ui::Tela::Morte: return ui::g_menu.foco_morte;
        default: return ui::g_menu.foco_unico;
    }
}

// Leva o foco até o item com o direcional e confirma.
void choose(ui::Acao action) {
    const ui::Tela screen = ui::tela_atual();
    const std::vector<ui::ItemMenu> items = ui::itens_da_tela(screen);
    const auto wanted = std::find_if(items.begin(), items.end(), [&](const ui::ItemMenu& item) { return item.acao == action; });
    REQUIRE(wanted != items.end());
    for (size_t i = 0; i < items.size() && focus_of(screen) != (int)(wanted - items.begin()); ++i) tap(Act::Down);
    REQUIRE(focus_of(screen) == (int)(wanted - items.begin()));
    tap(Act::Confirm);
}

// Abre a roda, aponta o setor e solta.
void wheel(int sector) {
    hold(Act::Wheel);
    frames(0.2f);
    REQUIRE(ui::roda_aberta());
    const float angle = (float)sector*45.0f*DEG2RAD;
    right_stick(std::sin(angle), std::cos(angle));
    frame();
    CHECK_EQ(ui::roda_setor(), sector);
    hold(Act::Wheel, false);
    frame();
    CHECK(!ui::roda_aberta());
    right_stick(0.0f, 0.0f);
    frame();
}
enum Sector { kRepair, kRefine, kParts, kModule, kPistol, kRange, kHome, kRover };

// ---- A primeira missão ----
using campaign::StepKind;

void stand_beside(campaign::SitePos at) {
    for (int i = 0; i < 16; ++i) {
        const float angle = (float)i*22.5f*DEG2RAD, x = (float)at.x + 2.0f*std::sin(angle), z = (float)at.z + 2.0f*std::cos(angle);
        if (!campaign::walkable(*g_world, world_to_tile(x), world_to_tile(z))) continue;
        stand_player_at(*g_world, x, z);
        reset_player_physics_runtime(true);
        return;
    }
    REQUIRE(false);
}

void fight() {
    const Creature* target = campaign::nearest_target();
    if (!target) return let_go();
    g_player.hp = 100;                              // o que se prova aqui é a pontaria
    if (g_selected != Block::LaserPistol) return tap(Act::SwapWeapon);
    const float away = std::hypot(target->x - g_player.pos.x, target->z - g_player.pos.y);
    steer_view({target->x, target->y + 0.4f, target->z});
    hold(Act::Aim, away < 30.0f);
    hold(Act::Use, away < 30.0f);
    left_stick(0.0f, away < 30.0f ? 0.0f : 1.0f);
}

void build_solar_panel() {
    if (!g_construction_queue.empty() || colony::ever_built(Block::SolarPanel)) return;
    tap(Act::Build);
    REQUIRE(g_show_build_menu);
    for (int i = 0; i < 12 && kBuildables[g_build_menu_selection].type != Block::SolarPanel; ++i) tap(i % 4 == 3 ? Act::TabRight : Act::Down);
    REQUIRE(kBuildables[g_build_menu_selection].type == Block::SolarPanel);
    tap(Act::Confirm);
    CHECK(!g_show_build_menu);
    REQUIRE(g_construction_queue.size() == 1);
}

void play_impact() {
    const campaign::Step* seen = nullptr;
    float spent = 0.0f;
    while (campaign::progress().mission == 0 && spent < 90.0f) {
        const campaign::Step* step = campaign::current_step();
        if (step != seen) {
            let_go();
            frame();
            spent = 0.0f;
            if (step && step->kind == StepKind::Interact) stand_beside(campaign::site(step->site));
            if (step && step->kind == StepKind::GoTo) {
                const campaign::SitePos at = campaign::site(step->site);
                stand_player_at(*g_world, (float)at.x, (float)at.z + step->radius + 4.0f);
                g_camera.yaw = 0.0f;
            }
        }
        seen = step;
        if (step) {
            switch (step->kind) {
                case StepKind::Scene: hold(Act::SkipScene, std::fmod(spent, 2.0f) < 1.5f); break;
                case StepKind::Interact: hold(Act::Interact); break;
                case StepKind::GoTo: left_stick(0.0f, 1.0f); break;
                case StepKind::Kill: fight(); break;
                case StepKind::Build: build_solar_panel(); break;
                default: break;
            }
        }
        frame();
        spent += kDt;
    }
    let_go();
    CASE("parou na etapa " << campaign::progress().step + 1);
    REQUIRE(campaign::progress().mission == 1);
}

}  // namespace

// ============================================================================ 1.14, item 1

TEST(controle, partida_inteira_sem_tocar_no_teclado) {
    plug();
    g_state = GameState::Menu;
    frame();
    REQUIRE(ui::tela_atual() == ui::Tela::Titulo);
    choose(ui::Acao::Novo);
    REQUIRE(ui::tela_atual() == ui::Tela::Mundos);
    tap(Act::Confirm);
    REQUIRE(g_state == GameState::Playing);
    REQUIRE(g_world != nullptr);

    play_impact();

    // mapa: andar, marcar, desmarcar, fechar
    tap(Act::Map);
    REQUIRE(g_minimap.world_map_open);
    const float pan = g_minimap.world_pan_x;
    left_stick(1.0f, 0.0f);
    frames(0.5f);
    left_stick(0.0f, 0.0f);
    CHECK_GE(g_minimap.world_pan_x, pan + 1.0f);
    const size_t marks = g_minimap.waypoints.size();
    tap(Act::MapMark);
    CHECK_EQ(g_minimap.waypoints.size(), marks + 1);
    tap(Act::MapUnmark);
    CHECK_EQ(g_minimap.waypoints.size(), marks);
    tap(Act::Back);
    CHECK(!g_minimap.world_map_open);
    CHECK(!g_show_build_menu);                      // o mesmo botão não abre a construção ao fechar o mapa

    // salvar, morrer, voltar
    tap(Act::Pause);
    REQUIRE(ui::tela_atual() == ui::Tela::Pausa);
    choose(ui::Acao::Salvar);
    CHECK(file_exists(world_slot_path(ui::g_menu.mundo_atual)));
    tap(Act::Back);
    REQUIRE(g_state == GameState::Playing);
    g_player.hp = 0;
    player_died(DeathCause::Creature, "Alfa");
    frames(1.2f);
    REQUIRE(ui::tela_atual() == ui::Tela::Morte);
    choose(ui::Acao::Retornar);
    REQUIRE(g_state == GameState::Playing);
    CHECK_GE(g_player.hp, 1);

    // sair
    frames(0.2f);
    tap(Act::Pause);
    choose(ui::Acao::MenuPrincipal);
    if (g_state == GameState::Paused) tap(Act::Confirm);    // havia o que salvar: pede de novo
    REQUIRE(g_state == GameState::Menu);
    choose(ui::Acao::Sair);
    CHECK(g_quit);
    g_quit = false;
    std::filesystem::remove(world_slot_path(ui::g_menu.mundo_atual));
}

TEST(controle, menus_repetem_trocam_de_aba_e_apagam_segurando) {
    plug();
    start_field();
    g_state = GameState::Settings;
    menu_preview_settings(ui::kAbaAudio, 1);
    frame();
    g_settings.music_volume = 0.20f;
    hold(Act::Right);
    frames(1.0f);
    hold(Act::Right, false);
    frame();
    CHECK_NEAR(g_settings.music_volume, 0.38f, 0.041f);     // um passo, e os outros segurando
    for (int i = 1; i <= ui::kAbas; ++i) {
        tap(Act::TabRight);
        CHECK_EQ(ui::g_menu.aba, (ui::kAbaAudio + i) % ui::kAbas);
    }
    left_stick(0.0f, -1.0f);                                // o analógico anda como o direcional
    frame();
    left_stick(0.0f, 0.0f);
    frame();
    CHECK_EQ(ui::g_menu.foco_config[ui::kAbaAudio], 2);
    tap(Act::Back);
    CHECK(g_state == GameState::Paused);

    const std::string path = world_slot_path(3);
    std::ofstream(path) << "x";
    g_state = GameState::Menu;
    menu_preview_worlds(false);
    frame();
    hold(Act::Erase);
    frames(1.0f);
    hold(Act::Erase, false);
    frame();
    CHECK(file_exists(path));
    hold(Act::Erase);
    frames(1.6f);
    CHECK(!file_exists(path));
    std::filesystem::remove(user_data_path("game_settings.json"));
}

// ============================================================================ 1.14, item 2

TEST(controle, toda_acao_tem_botao_ou_mora_na_roda) {
    constexpr std::array kElsewhere{Act::UseKey, Act::Place, Act::DialIn, Act::DialOut, Act::RepairSuit, Act::Refine, Act::MakeParts,
                                    Act::UpgradeModule, Act::UpgradeWeapon, Act::Recall, Act::RightRover, Act::RepairRover,
                                    Act::QuickSave, Act::QuickLoad};
    for (const char* name : {kXbox, kPlayStation}) {
        simulate_pad(0, true, name);
        for (int i = 0; i < (int)Act::Count; ++i) {
            const Act act = (Act)i;
            CASE(name << ", " << act_key(act) << " (" << i << ")");
            const bool elsewhere = std::find(kElsewhere.begin(), kElsewhere.end(), act) != kElsewhere.end();
            CHECK_EQ(act_button(act) == 0, elsewhere);
            if (elsewhere || act == Act::Run) continue;         // correr liga e desliga: teste próprio
            hold(act);
            actions_update(0, kDt);
            CHECK(act_down(act));
            hold(act, false);
            actions_update(0, kDt);
            CHECK(!act_down(act));
        }
    }
    CHECK(pad_style() == PadStyle::PlayStation);
}

TEST(controle, clique_do_analogico_corre_ate_aliviar) {
    plug();
    left_stick(0.0f, 1.0f);
    hold(Act::Run);
    actions_update(0, kDt);
    hold(Act::Run, false);
    for (int i = 0; i < 30; ++i) actions_update(0, kDt);
    CHECK(act_down(Act::Run));
    left_stick(0.0f, 0.3f);
    actions_update(0, kDt);
    CHECK(!act_down(Act::Run));
}

TEST(controle, passo_segue_a_inclinacao) {
    plug();
    start_field();
    const auto speed = [](float tilt) {
        left_stick(0.0f, tilt);
        frames(1.0f);
        return vec2_length(g_player.vel);
    };
    const float slow = speed(0.35f), full = speed(1.0f);
    CHECK_GE(slow, 0.3f);
    CHECK_LE(slow, 0.7f*full);
    left_stick(0.0f, 0.0f);
}

// ============================================================================ 1.14, item 3

TEST(controle, dica_segue_o_aparelho_no_mesmo_quadro) {
    const std::string hint = "Aperte {construir}.";
    actions_update(0, kDt);
    CHECK_EQ(ui::traduzir(hint), std::string("Aperte B."));
    simulate_pad_button(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT, true);
    actions_update(0, kDt);
    CHECK(ui::dicas_de_controle());
    CHECK(ui::traduzir(hint) != "Aperte B.");
    simulate_pad_button(0, GAMEPAD_BUTTON_RIGHT_FACE_LEFT, false);
    for (int i = 0; i < 60; ++i) actions_update(0, kDt);

    simulate_mouse_position(5.0f, 3.0f);                    // um esbarrão na mesa
    for (int i = 0; i < 30; ++i) actions_update(0, kDt);
    CHECK(uses_pad());
    simulate_mouse_position(160.0f, 40.0f);
    actions_update(0, kDt);
    CHECK(!uses_pad());

    for (int i = 0; i < 60; ++i) actions_update(0, kDt);
    left_stick(0.0f, 1.0f);
    actions_update(0, kDt);
    CHECK(uses_pad());
    left_stick(0.0f, 0.0f);
    for (int i = 0; i < 60; ++i) actions_update(0, kDt);
    simulate_key(KEY_W, true);
    actions_update(0, kDt);
    CHECK(!uses_pad());
    CHECK_EQ(ui::traduzir(hint), std::string("Aperte B."));
}

TEST(controle, botao_segurado_so_vale_de_novo_depois_de_solto) {
    plug();
    hold(Act::Confirm);
    actions_update(0, kDt);
    CHECK(act_down(Act::Confirm));
    actions_update(1, kDt);                                 // a tela trocou com o A ainda embaixo do dedo
    CHECK(!act_down(Act::Jump));
    hold(Act::Confirm, false);
    actions_update(1, kDt);
    hold(Act::Jump);
    actions_update(1, kDt);
    CHECK(act_down(Act::Jump));

    simulate_focus(false);                                  // outra janela veio para a frente
    actions_update(1, kDt);
    CHECK(!act_down(Act::Jump));
    simulate_focus(true);
    actions_update(1, kDt);
    CHECK(!act_down(Act::Jump));                            // voltar não é apertar de novo
    hold(Act::Jump, false);
    actions_update(1, kDt);
    hold(Act::Jump);
    actions_update(1, kDt);
    CHECK(act_down(Act::Jump));
    hold(Act::Jump, false);

    start_field();
    hold(Act::OptionOne);
    ui::Escolha choice;
    ui::campanha_escolha(&choice);                          // a escolha surge com o botão já embaixo do dedo
    frame();
    CHECK(!act_down(Act::OptionOne));
    ui::campanha_escolha(nullptr);
    frame();
    CHECK(!act_down(Act::OptionOne));
    hold(Act::OptionOne, false);
    frame();
    hold(Act::OptionOne);
    frame();
    CHECK(act_down(Act::OptionOne));
    let_go();
}

TEST(controle, corrida_ignora_o_clique_que_atravessou_a_troca_de_tela) {
    plug();
    left_stick(0.0f, 1.0f);
    hold(Act::Run);
    actions_update(1, kDt);
    CHECK(!act_down(Act::Run));
    actions_update(1, kDt);
    CHECK(!act_down(Act::Run));
    let_go();
}

TEST(controle, roda_nao_faz_nada_quando_fecha_sem_soltar) {
    plug();
    start_field();
    fill_bag();
    g_suit_integrity = 40.0f;
    const auto point_at_repair = [] {
        hold(Act::Wheel);
        frames(0.2f);
        REQUIRE(ui::roda_aberta());
        right_stick(0.0f, 1.0f);
        frame();
        CHECK_EQ(ui::roda_setor(), (int)kRepair);
    };

    point_at_repair();
    simulate_focus(false);
    frames(0.2f);
    CHECK(!ui::roda_aberta());
    CHECK_LE(g_suit_integrity, 40.0f);
    simulate_focus(true);
    frames(0.5f);
    CHECK(!ui::roda_aberta());                              // o LB continua embaixo do dedo e não reabre
    let_go();
    frames(0.1f);
    CHECK_LE(g_suit_integrity, 40.0f);

    point_at_repair();
    ui::Escolha choice;
    ui::campanha_escolha(&choice);
    frame();
    CHECK(!ui::roda_aberta());
    CHECK_LE(g_suit_integrity, 40.0f);
    ui::campanha_escolha(nullptr);
    let_go();
    frames(0.1f);
    CHECK_LE(g_suit_integrity, 40.0f);

    // Minimizada, a janela sai e volta sem o jogo rodar nenhum quadro; o LB foi solto nesse meio tempo.
    point_at_repair();
    simulate_focus(false);
    simulate_focus(true);
    hold(Act::Wheel, false);
    frames(0.2f);
    CHECK(!ui::roda_aberta());
    CHECK_LE(g_suit_integrity, 40.0f);
    let_go();
}

// ============================================================================ 1.14, item 4

TEST(controle, zona_morta_e_curva) {
    CHECK_EQ(vec2_length(shape_stick({0.10f, 0.11f}, 0.16f, 1.8f)), 0.0f);
    CHECK_NEAR(vec2_length(shape_stick({0.96f, 0.0f}, 0.16f, 1.8f)), 1.0f, 1e-4f);
    CHECK_NEAR(vec2_length(shape_stick({0.9f, 0.9f}, 0.16f, 1.0f)), 1.0f, 1e-4f);     // a diagonal não passa de 1
    float last = 0.0f;
    for (float tilt = 0.17f; tilt < 0.95f; tilt += 0.05f) {
        const float fine = shape_stick({tilt, 0.0f}, 0.16f, 1.8f).x;
        CHECK_GE(fine, last);
        CHECK_LE(fine, shape_stick({tilt, 0.0f}, 0.16f, 1.0f).x);
        last = fine;
    }
}

TEST(controle, analogico_gasto_nao_mexe_em_nada) {
    plug();
    start_field();
    frames(0.5f);
    left_stick(0.09f, -0.11f);
    right_stick(-0.12f, 0.08f);
    const float yaw = g_camera.yaw, pitch = g_camera.pitch;
    const Vec2 at = g_player.pos;
    frames(3.0f);
    CHECK_EQ(g_camera.yaw, yaw);
    CHECK_EQ(g_camera.pitch, pitch);
    CHECK_NEAR(g_player.pos.x, at.x, 1e-3f);
    CHECK_NEAR(g_player.pos.y, at.y, 1e-3f);
}

TEST(controle, segurar_repete_cada_vez_mais_rapido) {
    HoldRepeat repeat;
    const auto steps = [&](float seconds) {
        int count = 0;
        for (int i = 0; i < (int)std::lround(seconds/kDt); ++i) count += repeat.step(true, kDt);
        return count;
    };
    CHECK_EQ(steps(0.30f), 1);
    const int slow = steps(1.0f), fast = (steps(0.5f), steps(1.0f));
    CHECK_NEAR(slow, 12, 1);
    CHECK_GE(fast, 2*slow);
    CHECK(!repeat.step(false, kDt));
    CHECK(repeat.step(true, kDt));
}

// ============================================================================ 1.14, item 5

TEST(controle, teclado_e_mouse_continuam_iguais) {
    g_settings = GameSettings{};
    start_field();
    frames(0.3f);
    const float yaw = g_camera.yaw, pitch = g_camera.pitch;
    for (int i = 0; i < 30; ++i) {
        simulate_mouse_position(20.0f*(float)i, 9.0f*(float)i);
        frame();
    }
    CHECK_EQ(g_camera.yaw, yaw);
    CHECK_EQ(g_camera.pitch, pitch);
    CHECK(!pad_aim().ring);
    simulate_key(KEY_W, true);
    actions_update(0, kDt);
    CHECK_EQ(act_move().y, 1.0f);
    simulate_key(KEY_D, true);
    actions_update(0, kDt);
    CHECK_EQ(act_move().x, 1.0f);
    CHECK_EQ(act_look().x, 0.0f);
    CHECK(!ui::roda_aberta());
}

// ============================================================================ 1.14, item 6

TEST(controle, desligar_no_combate_pausa_antes_do_golpe) {
    plug();
    start_field();
    Creature& beast = add_creature(tile_center(kFieldX) + 2.0f, tile_center(kFieldZ));
    beast.hunting = true;
    frames(0.2f);
    const int hp = g_player.hp;
    simulate_pad(0, false);
    frame();
    CHECK(g_state == GameState::Paused);
    CHECK(ui::tela_atual() == ui::Tela::SemControle);
    CHECK_EQ(g_player.hp, hp);
    frames(3.0f);
    CHECK_EQ(g_player.hp, hp);

    simulate_pad(0, true, kXbox);
    frame();
    CHECK(ui::g_menu.controle_voltou);
    CHECK(uses_pad());                                      // a tela já mostra o botão que continua
    tap(Act::Confirm);
    CHECK(g_state == GameState::Playing);
}

TEST(controle, desligar_o_que_ninguem_usa_so_avisa) {
    plug();
    start_field();
    simulate_key(KEY_W, true);
    for (int i = 0; i < 60; ++i) frame();
    simulate_key(KEY_W, false);
    REQUIRE(!uses_pad());
    simulate_pad(0, false);
    frame();
    CHECK(g_state == GameState::Playing);
    const auto& recent = ui::g_hud.avisos.recentes;
    CHECK(std::any_of(recent.begin(), recent.end(), [](const auto& entry) { return entry.first == "Controle desconectado"; }));
}

// ============================================================================ 1.14, item 7

TEST(controle, roda_faz_as_acoes_raras) {
    plug();
    start_field();
    fill_bag();
    g_suit_integrity = 40.0f;
    wheel(kRepair);
    CHECK_NEAR(g_suit_integrity, 65.0f, 0.2f);

    const int range = ui::mostrador_lado();
    wheel(kRange);
    CHECK(ui::mostrador_lado() != range);

    // Uma Oficina três metros à frente.
    const int x = kFieldX, z = kFieldZ - 3;
    g_world->set(x, z, Block::Workshop);
    Module shop;
    shop.x = x;
    shop.y = z;
    shop.type = Block::Workshop;
    g_modules.push_back(shop);
    frames(0.2f);
    REQUIRE(g_has_target && g_target_x == x && g_target_y == z);
    const int alloy = g_inventory[(int)Block::RefinedAlloy], parts = g_inventory[(int)Block::Components];
    wheel(kRefine);
    CHECK_EQ(g_inventory[(int)Block::RefinedAlloy], alloy + 5);
    wheel(kParts);
    CHECK_GE(g_inventory[(int)Block::Components], parts + 1);
    wheel(kModule);
    CHECK(g_modules.back().upgraded);
    g_inventory[(int)Block::LaserPistol] = 1;
    const std::string level = weapon_level_name();
    wheel(kPistol);
    CHECK(weapon_level_name() != level);

    wheel(kHome);
    CHECK_LE(std::hypot(g_player.pos.x - (float)g_base_x, g_player.pos.y - (float)g_base_y), 50.0f);      // diante da eclusa
}

TEST(controle, roda_diz_por_que_nao_e_nao_faz) {
    plug();
    start_field();
    g_inventory.fill(0);
    g_suit_integrity = 40.0f;
    for (const Act act : {Act::RepairSuit, Act::Refine, Act::MakeParts, Act::UpgradeModule, Act::UpgradeWeapon}) {
        CASE(act_key(act));
        CHECK(!rare_refusal(act).why.empty());
    }
    for (const Sector sector : {kRepair, kRefine, kParts, kModule, kPistol}) wheel(sector);
    CHECK_LE(g_suit_integrity, 40.0f);
    CHECK_EQ(g_inventory[(int)Block::RefinedAlloy] + g_inventory[(int)Block::Components] + g_inventory[(int)Block::LaserPistol], 0);

    g_inventory.fill(500);
    hold(Act::Wheel);                                       // B desiste
    frames(0.2f);
    right_stick(0.0f, 1.0f);
    frame();
    tap(Act::Back);
    CHECK(!ui::roda_aberta());
    hold(Act::Wheel, false);
    frames(0.1f);
    CHECK_LE(g_suit_integrity, 40.0f);
    CHECK(!g_show_build_menu);
}

TEST(controle, voando_o_b_desce_em_vez_de_abrir_a_construcao) {
    plug();
    start_field();
    hold(Act::Jump);
    frames(2.0f);
    hold(Act::Jump, false);
    REQUIRE(g_physics.flight.airborne);
    hold(Act::Descend);
    frames(1.2f);
    CHECK(!g_show_build_menu);
    CHECK_LE(g_player.vel_y, -4.0f);
    CHECK_GE(g_player.vel_y, -8.0f);
    hold(Act::Descend, false);
    frames(3.0f);
    REQUIRE(g_player.on_ground);
    CHECK_EQ(g_player.hp, 100);
    tap(Act::Build);
    CHECK(g_show_build_menu);
}

TEST(controle, roda_nao_para_o_jogo_nem_gira_a_camera) {
    plug();
    start_field();
    frames(0.3f);
    const float yaw = g_camera.yaw, z = g_player.pos.y;
    left_stick(0.0f, 1.0f);
    hold(Act::Wheel);
    right_stick(1.0f, 0.0f);
    frames(1.0f);
    CHECK(ui::roda_aberta());
    CHECK_NEAR(g_camera.yaw, yaw, 1e-3f);
    CHECK_LE(g_player.pos.y, z - 1.0f);
    let_go();
}

TEST(controle, roda_desvira_o_rover) {
    plug();
    start_field();
    rover::place_at(tile_center(kFieldX) + 6.0f, tile_center(kFieldZ), 0.0f);
    stand_player_at(*g_world, tile_center(kFieldX) + 4.0f, tile_center(kFieldZ));
    REQUIRE(rover::enter());
    frames(0.5f);

    // De cabeça para baixo, com o jogador ao volante.
    const physics::Pose at = rover::state().pose;
    physics::Body body = physics::kNone;
    for (const physics::Body other : physics::active())
        if (vec3_length(vec3_sub(physics::pose(other).position, at.position)) < 0.5f) body = other;
    REQUIRE(body != physics::kNone);
    physics::Pose upside = at;
    upside.rotation = physics::multiply(at.rotation, physics::turn({0.0f, 0.0f, 1.0f}, kPi));
    upside.position.y += 1.5f;
    physics::place(body, upside);
    frames(2.0f);
    REQUIRE(rover::tipped());
    REQUIRE(rover::driving());

    CHECK(rare_refusal(Act::RightRover).why.empty());
    wheel(kRover);
    frames(1.0f);
    CHECK(!rover::tipped());
    CHECK(rover::driving());
    // Ao volante, RT acelera e LT freia e dá ré.
    frames(0.5f);
    const float z = rover::state().pose.position.z;
    hold(Act::Use);
    frames(2.0f);
    hold(Act::Use, false);
    CHECK_GE(std::fabs(rover::state().pose.position.z - z), 2.0f);
}

// ============================================================================ mira

TEST(controle, mira_sem_cursor_acha_o_que_esta_a_frente) {
    plug();
    start_field();
    g_camera.pitch = 2.0f;                                  // olhando o horizonte
    frames(0.5f);
    CHECK(pad_aim().ring);
    CHECK(g_has_target && g_target_in_range);
    CHECK_EQ(g_target_x, kFieldX);
    CHECK_EQ(g_target_y, kFieldZ - 3);

    // O cristal ao lado do centro puxa a mira; a câmera fica onde está.
    stand_player_at(*g_world, tile_center(kFieldX) + 0.3f, tile_center(kFieldZ));
    g_world->set(kFieldX + 1, kFieldZ - 3, Block::Crystal);
    const float yaw = g_camera.yaw;
    frames(0.3f);
    CHECK_EQ(g_target_x, kFieldX + 1);
    CHECK(pad_aim().prize == Block::Crystal);
    CHECK_EQ(g_camera.yaw, yaw);

    const int crystals = g_inventory[(int)Block::Crystal];
    hold(Act::Use);
    frames(4.0f);
    hold(Act::Use, false);
    frames(1.0f);
    CHECK(g_world->get(kFieldX + 1, kFieldZ - 3) != Block::Crystal);
    CHECK_GE(g_inventory[(int)Block::Crystal] + (int)g_drops.size(), crystals + 1);
}

TEST(controle, gatilho_mostra_antes_de_colocar) {
    plug();
    start_field();
    g_camera.pitch = 2.0f;
    g_inventory[(int)Block::Dirt] = 3;
    frames(0.5f);
    const auto placed = [] { return g_world->stack_height_at(kFieldX, kFieldZ - 3) + (g_world->get(kFieldX, kFieldZ - 3) != Block::Air); };
    const int before = placed();
    hold(Act::Aim);
    frames(0.3f);
    CHECK(pad_aim().ghost);
    CHECK_EQ(pad_aim().refusal, std::string());
    CHECK_EQ(placed(), before);                             // mostrar ainda não é colocar
    hold(Act::Use);
    frame();
    hold(Act::Use, false);
    frame();
    CHECK_EQ(g_inventory[(int)Block::Dirt], 2);
    CHECK_EQ(placed(), before + 1);

    g_inventory[(int)Block::Dirt] = 0;
    frame();
    CHECK_EQ(pad_aim().refusal, std::string("Acabou: Terra."));
    hold(Act::Use);
    frame();
    CHECK_EQ(placed(), before + 1);
    let_go();
}

TEST(controle, ajuda_de_mira_segue_o_nivel) {
    plug();
    start_field();
    const Vec3 eye{g_player.pos.x, g_player.pos_y + 1.6f, g_player.pos.y};
    Creature& beast = add_creature(g_player.pos.x, g_player.pos.y - 30.0f);
    g_settings.pad_aim_assist = 2;
    Vec3 at{};
    REQUIRE(aim_assist_pull(eye, {0.0f, -0.03f, -1.0f}, at));
    const auto view = [&](float degrees) {
        const Vec3 to = vec3_sub(at, eye);
        const float c = std::cos(degrees*DEG2RAD), s = std::sin(degrees*DEG2RAD);
        return Vec3{to.x*c - to.z*s, to.y, to.x*s + to.z*c};
    };
    struct Expected { int level; float off, friction; bool pull; };
    for (const Expected& e : {Expected{0, 0.0f, 1.0f, false}, {1, 2.0f, 0.6f, true}, {1, 4.5f, 1.0f, true}, {1, 9.0f, 1.0f, false},
                              {2, 2.0f, 0.4f, true}, {2, 4.5f, 0.4f, true}, {2, 9.0f, 1.0f, true}, {2, 20.0f, 1.0f, false}}) {
        CASE("nivel " << e.level << " a " << e.off << " graus");
        g_settings.pad_aim_assist = e.level;
        Vec3 ignored{};
        CHECK_NEAR(aim_assist(eye, view(e.off), false).friction, e.friction, 1e-4f);
        CHECK_EQ(aim_assist_pull(eye, view(e.off), ignored), e.pull);
    }

    // Nem a criatura morta nem a que está atrás de uma parede puxam ou freiam.
    g_settings.pad_aim_assist = 2;
    const auto ignores = [&] {
        Vec3 ignored{};
        CHECK_NEAR(aim_assist(eye, view(0.0f), false).friction, 1.0f, 1e-4f);
        CHECK(!aim_assist_pull(eye, view(0.0f), ignored));
    };
    const int hp = beast.hp;
    beast.hp = 0;
    ignores();
    beast.hp = hp;
    const auto wall = [](int height) {
        for (int x = kFieldX - 3; x <= kFieldX + 3; ++x)
            for (int z = kFieldZ - 16; z <= kFieldZ - 14; ++z) g_world->set_height(x, z, (int16_t)height);
    };
    wall(48);
    ignores();
    wall(40);
    // Forte acompanha 30% do movimento, e só com o gatilho de mira.
    if (beast.body.ready()) return;
    g_settings.pad_aim_assist = 2;
    aim_assist(eye, view(0.0f), true);
    beast.x += 0.5f;
    CHECK_NEAR(aim_assist(eye, view(0.0f), true).yaw, -0.3f*std::atan(0.5f/30.0f)*RAD2DEG, 0.02f);
    beast.x += 0.5f;
    CHECK_EQ(aim_assist(eye, view(0.0f), false).yaw, 0.0f);
}

TEST(controle, atira_onde_a_camera_aponta) {
    plug();
    start_field();
    fill_bag();
    g_settings.pad_aim_assist = 0;
    g_selected = Block::LaserPistol;
    Creature& beast = add_creature(g_player.pos.x + 6.0f, g_player.pos.y - 12.0f);
    beast.hunting = false;
    const int hp = beast.hp;
    bool hurt = false;
    for (int i = 0; i < 60*6 && !hurt; ++i) {
        if (g_creatures.empty() || g_creatures.front().hp < hp) { hurt = true; break; }
        const Creature& c = g_creatures.front();
        steer_view({c.x, c.y + 0.4f, c.z});
        hold(Act::Aim);
        hold(Act::Use, i > 90);
        frame();
    }
    CHECK(hurt);
    CHECK(aim_camera_active());
    let_go();
    frames(0.3f);
    CHECK(!aim_camera_active());
}

// ============================================================================ vibração, ajustes e dois jogadores

TEST(controle, vibra_so_para_quem_usa_controle_e_nunca_nos_testes) {
    start_field();
    rumble(Rumble::Hurt);
    CHECK_EQ(rumble_level().low, 0.0f);                     // no teclado, nada
    plug();
    start_field();
    rumble(Rumble::Hurt);
    CHECK_NEAR(rumble_level().low, 0.60f*g_settings.pad_vibration, 1e-4f);
    g_settings.pad_vibration = 0.0f;
    CHECK_EQ(rumble_level().low, 0.0f);
    g_settings.pad_vibration = 1.0f;
    g_state = GameState::Paused;
    rumble_update(kDt);
    CHECK_EQ(rumble_level().low, 0.0f);                     // pausado não treme
    for (int event = 0; event < (int)Rumble::Count; ++event) {
        rumble((Rumble)event);
        rumble_update(kDt);
    }
    CHECK_EQ(rumble_orders(), 0);
}

TEST(controle, ajustes_salvam_e_voltam) {
    reload_game_settings(true);
    g_settings.pad_sensitivity = 1.4f;
    g_settings.pad_aim_sensitivity = 0.7f;
    g_settings.pad_invert_y = true;
    g_settings.pad_vibration = 0.3f;
    g_settings.pad_dead_zone = 0.22f;
    g_settings.pad_aim_assist = 2;
    g_settings.pad_glyphs = 2;
    save_game_settings();
    g_settings = GameSettings{};
    CHECK(reload_game_settings(false));
    CHECK_NEAR(g_settings.pad_sensitivity, 1.4f, 1e-3f);
    CHECK_NEAR(g_settings.pad_aim_sensitivity, 0.7f, 1e-3f);
    CHECK(g_settings.pad_invert_y);
    CHECK_NEAR(g_settings.pad_vibration, 0.3f, 1e-3f);
    CHECK_NEAR(g_settings.pad_dead_zone, 0.22f, 1e-3f);
    CHECK_EQ(g_settings.pad_aim_assist, 2);
    CHECK_EQ(g_settings.pad_glyphs, 2);

    const auto load = [](const char* text) {
        std::ofstream(user_data_path("game_settings.json"), std::ios::trunc) << text;
        CHECK(reload_game_settings(false));
    };
    load(R"({"pad_sensitivity": 50, "pad_aim_sensitivity": -3, "pad_vibration": 7, "pad_dead_zone": 0.9,
             "pad_aim_assist": 9, "pad_glyphs": -1})");
    CHECK_NEAR(g_settings.pad_sensitivity, 2.0f, 1e-3f);
    CHECK_NEAR(g_settings.pad_aim_sensitivity, 0.5f, 1e-3f);
    CHECK_NEAR(g_settings.pad_vibration, 1.0f, 1e-3f);
    CHECK_NEAR(g_settings.pad_dead_zone, 0.40f, 1e-3f);
    CHECK_EQ(g_settings.pad_aim_assist, 2);
    CHECK_EQ(g_settings.pad_glyphs, 0);

    // Arquivo de antes do controle: valem os padrões.
    load(R"({"ui_scale": 1.25})");
    const GameSettings fresh;
    CHECK_NEAR(g_settings.ui_scale, 1.25f, 1e-3f);
    CHECK_NEAR(g_settings.pad_sensitivity, fresh.pad_sensitivity, 1e-3f);
    CHECK_NEAR(g_settings.pad_dead_zone, fresh.pad_dead_zone, 1e-3f);
    CHECK_EQ(g_settings.pad_aim_assist, fresh.pad_aim_assist);
    CHECK_EQ(g_settings.pad_glyphs, fresh.pad_glyphs);
    std::filesystem::remove(user_data_path("game_settings.json"));
}

// ============================================================================ quem manda no cursor, no foco e no assento

TEST(controle, cursor_tem_um_dono_so) {
    input_capture_view(true);                               // "girar câmera sempre"
    input_show_cursor(false);                               // mexeu no controle
    input_show_cursor(true);                                // voltou ao mouse
    CHECK(input_cursor_mode() == CursorMode::Locked);
    input_capture_mouse(true);
    input_capture_mouse(false);                             // baixar a mira não solta o giro da vista
    CHECK(input_cursor_mode() == CursorMode::Locked);
    input_capture_view(false);
    CHECK(input_cursor_mode() == CursorMode::Shown);
    input_show_cursor(false);
    CHECK(input_cursor_mode() == CursorMode::Hidden);
}

TEST(controle, vibracao_para_ao_sair_da_frente) {
    plug();
    start_field();
    rumble(Rumble::Hurt);
    simulate_focus(false);
    rumble_update(kDt);
    simulate_focus(true);
    CHECK_EQ(rumble_level().low, 0.0f);
}

TEST(controle, mouse_escondido_nao_leva_o_foco_do_menu) {
    simulate_mouse_position(100.0f, 100.0f);
    for (int i = 0; i < 60; ++i) actions_update(0, kDt);
    plug();
    start_field();
    tap(Act::Pause);
    REQUIRE(ui::tela_atual() == ui::Tela::Pausa);
    frame();
    ui::g_areas = {{{0.0f, 0.0f, 1920.0f, 1080.0f}, ui::Alvo::Item, 3}};
    simulate_mouse_position(105.0f, 100.0f);                // um esbarrão, que não troca de aparelho
    frame();
    REQUIRE(uses_pad());
    CHECK_EQ(ui::g_menu.foco_pausa, 0);
}

TEST(controle, mouse_escondido_nao_mexe_na_construcao) {
    simulate_mouse_position(100.0f, 100.0f);
    for (int i = 0; i < 60; ++i) actions_update(0, kDt);
    plug();
    start_field();
    tap(Act::Build);
    REQUIRE(g_show_build_menu);
    frames(0.6f);
    const int chosen = g_build_menu_selection;
    simulate_mouse_position(283.0f, 500.0f);                // sobre a lista de categorias
    for (float y = 150.0f; y < 900.0f; y += 40.0f) {
        simulate_mouse_position(283.0f, y);
        simulate_mouse_position(283.0f, y + 1.0f);
        g_mouse_left_clicked = false;
        update_build_menu_input();                          // sem passar por desk_used(): o controle continua mandando
        CHECK_EQ(g_build_menu_selection, chosen);
    }
    g_show_build_menu = false;
}

TEST(controle, mudar_de_mundo_com_y_segurado_nao_apaga) {
    plug();
    const std::string first = world_slot_path(1), second = world_slot_path(2);
    std::ofstream(first) << "x";
    std::ofstream(second) << "x";
    g_state = GameState::Menu;
    menu_preview_worlds(false);
    frame();
    ui::g_menu.foco_mundo = 1;
    hold(Act::Erase);
    frames(1.0f);
    tap(Act::Up);                                           // outro mundo, sem soltar o Y
    REQUIRE(ui::g_menu.foco_mundo == 0);
    frames(2.0f);
    CHECK(file_exists(first));
    CHECK(file_exists(second));
    hold(Act::Erase, false);
    frame();
    hold(Act::Erase);
    frames(1.6f);
    CHECK(!file_exists(first));
    CHECK(file_exists(second));
    hold(Act::Erase, false);
    std::filesystem::remove(second);
}

TEST(controle, menu_principal_esquece_o_controle_desligado) {
    plug();
    start_field();
    simulate_pad(0, false);
    frame();
    REQUIRE(ui::tela_atual() == ui::Tela::SemControle);
    simulate_pad(0, true, kXbox);
    frame();
    choose(ui::Acao::MenuPrincipal);
    if (g_state != GameState::Menu) tap(Act::Confirm);
    REQUIRE(g_state == GameState::Menu);
    CHECK(!ui::g_menu.sem_controle);
}

TEST(controle, entrar_no_rover_mirando_baixa_a_arma) {
    plug();
    start_field();
    fill_bag();
    g_selected = Block::LaserPistol;
    rover::place_at(tile_center(kFieldX) + 6.0f, tile_center(kFieldZ), 0.0f);
    stand_player_at(*g_world, tile_center(kFieldX) + 4.0f, tile_center(kFieldZ));
    hold(Act::Aim);
    frames(0.3f);
    REQUIRE(aim_camera_active());
    REQUIRE(rover::enter());
    frames(0.5f);
    CHECK(!aim_camera_active());
    let_go();
}

TEST(controle, assento_preso_sem_controle_continua_no_teclado) {
    actions_assign(0, Device::Pad1);
    simulate_pad(0, true, kXbox);
    actions_update(0, kDt);
    simulate_pad(0, false);
    actions_update(0, kDt);
    CHECK_EQ(take_lost_pad(), 0);
    simulate_key(KEY_W, true);
    actions_update(0, kDt);
    CHECK(!uses_pad());
    CHECK_EQ(act_move().y, 1.0f);
    simulate_pad(0, true, kXbox);                           // o controle volta e o assento é só dele
    actions_update(0, kDt);
    CHECK(uses_pad());
    CHECK_EQ(act_move().y, 0.0f);

    actions_assign(1, Device::Pad2);
    simulate_pad(1, true, kPlayStation);
    actions_update(0, kDt);
    take_lost_pad();
    simulate_pad(0, false);
    simulate_pad(1, false);
    actions_update(0, kDt);
    CHECK_EQ(take_lost_pad(), 0);
    CHECK_EQ(take_lost_pad(), 1);
    CHECK_EQ(take_lost_pad(), -1);
    CHECK_EQ(act_move(1).y, 0.0f);                          // o teclado é de um só
}

TEST(controle, cada_jogador_ouve_so_o_seu) {
    actions_assign(0, Device::Pad1);
    actions_assign(1, Device::Pad2);
    simulate_pad(0, true, kXbox);
    simulate_pad(1, true, kPlayStation);
    hold(Act::Jump, true, 1);
    left_stick(0.0f, 1.0f, 0);
    simulate_key(KEY_SPACE, true);
    actions_update(0, kDt);
    CHECK(act_down(Act::Jump, 1));
    CHECK(!act_down(Act::Jump, 0));
    CHECK_GE(act_move(0).y, 0.9f);
    CHECK_EQ(act_move(1).y, 0.0f);
    CHECK(pad_style(0) == PadStyle::Xbox);
    CHECK(pad_style(1) == PadStyle::PlayStation);
    take_lost_pad();
    simulate_pad(1, false);
    actions_update(0, kDt);
    CHECK_EQ(take_lost_pad(), 1);
}
