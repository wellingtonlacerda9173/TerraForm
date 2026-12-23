// Menus e configuracoes novas: o que o jogador perde se quebrar.

#include "test_framework.h"

#include "config_io.h"
#include "game_state.h"
#include "input.h"
#include "raylib_platform.h"
#include "ui_menu.h"
#include "user_paths.h"
#include "world_slots.h"

#include <filesystem>
#include <fstream>

extern GameSettings g_settings;

static constexpr float kDt = 1.0f / 60.0f;

static void segurar(int tecla, float segundos) {
    simulate_key(tecla, true);
    for (float t = 0.0f; t < segundos; t += kDt) update_menu_input(kDt);
    simulate_key(tecla, false);
    update_menu_input(kDt);
}

static void tocar(int tecla) { segurar(tecla, kDt); }

TEST(interface, configuracoes_salvam_e_voltam) {
    reload_game_settings(true);
    g_settings.difficulty = 2;
    g_settings.mouse_look_always = true;
    g_settings.camera_shake = false;
    g_settings.hud_always_visible = true;
    g_settings.subtitles = 0;
    g_settings.graphics_quality = 2;
    g_settings.fullscreen = false;
    g_settings.vsync = false;
    g_settings.music_volume = 0.42f;
    save_game_settings();

    g_settings = GameSettings{};
    CHECK(reload_game_settings(false));
    CHECK_EQ(g_settings.difficulty, 2);
    CHECK(g_settings.mouse_look_always);
    CHECK(!g_settings.camera_shake);
    CHECK(g_settings.hud_always_visible);
    CHECK_EQ(g_settings.subtitles, 0);
    CHECK_EQ(g_settings.graphics_quality, 2);
    CHECK(!g_settings.fullscreen);
    CHECK(!g_settings.vsync);
    CHECK_NEAR(g_settings.music_volume, 0.42f, 0.001f);
    std::filesystem::remove(user_data_path("game_settings.json"));
}

TEST(interface, arquivo_antigo_abre_com_os_padroes) {
    std::ofstream(user_data_path("game_settings.json")) << "{ \"music_volume\": 0.3, \"invert_y\": true }\n";
    CHECK(reload_game_settings(false));
    CHECK(g_settings.invert_y);
    CHECK_NEAR(g_settings.music_volume, 0.3f, 0.001f);
    CHECK_EQ(g_settings.difficulty, 1);
    CHECK(!g_settings.mouse_look_always);
    CHECK(g_settings.camera_shake);
    CHECK(!g_settings.hud_always_visible);
    CHECK_EQ(g_settings.subtitles, 1);
    CHECK_EQ(g_settings.graphics_quality, 1);
    CHECK(g_settings.fullscreen);
    CHECK(g_settings.vsync);
    std::filesystem::remove(user_data_path("game_settings.json"));
}

TEST(interface, volume_anda_de_2_em_2) {
    reload_game_settings(true);
    g_state = GameState::Settings;
    menu_preview_settings(2, 1);
    update_menu_input(kDt);
    g_settings.music_volume = 0.60f;
    tocar(KEY_D);
    CHECK_NEAR(g_settings.music_volume, 0.62f, 0.0001f);
    tocar(KEY_A);
    tocar(KEY_A);
    CHECK_NEAR(g_settings.music_volume, 0.58f, 0.0001f);
    std::filesystem::remove(user_data_path("game_settings.json"));
}

TEST(interface, apagar_mundo_exige_segurar) {
    const std::string caminho = world_slot_path(3);
    std::ofstream(caminho) << "x";
    g_state = GameState::Menu;
    menu_preview_worlds(false);
    update_menu_input(kDt);
    segurar(KEY_DELETE, 1.0f);
    CHECK(file_exists(caminho));
    segurar(KEY_DELETE, 1.6f);
    CHECK(!file_exists(caminho));
}

TEST(interface, sair_sem_salvar_exige_confirmar) {
    g_state = GameState::Paused;
    update_menu_input(kDt);
    for (int i = 0; i < 4; ++i) tocar(KEY_S);   // Menu principal
    tocar(KEY_ENTER);
    CHECK(g_state == GameState::Paused);
    tocar(KEY_W);                               // mover o foco cancela
    tocar(KEY_S);
    tocar(KEY_ENTER);
    CHECK(g_state == GameState::Paused);
    tocar(KEY_ENTER);
    CHECK(g_state == GameState::Menu);
}
