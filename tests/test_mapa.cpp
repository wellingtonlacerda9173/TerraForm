// Mapa e construcao: o clique cai na coluna certa, marcadores, textura do relevo e menu de construcao.

#include "test_framework.h"

#include "config_types.h"
#include "game_state.h"
#include "input.h"
#include "inventory_crafting.h"
#include "minimap.h"
#include "modules_building.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "ui_build_menu.h"
#include "ui/map_screen.h"
#include "ui/map_texture.h"
#include "world.h"

extern World* g_world;
extern MiniMapRuntime g_minimap;
extern MapConfig g_map_cfg;
extern bool g_show_build_menu;
extern int g_build_menu_selection;
extern UnlockProgress g_unlocks;

static void mundo_plano(int w, int h) {
    g_world = new World(w, h, 1, false);
    g_minimap.world_zoom = 1.0f;
    g_minimap.world_pan_x = w * 0.5f;
    g_minimap.world_pan_y = h * 0.5f;
}

static void tocar(int tecla) {
    simulate_key(tecla, true);
    update_build_menu_input();
    simulate_key(tecla, false);
    update_build_menu_input();
}

TEST(mapa, tela_e_coluna_voltam_no_mesmo_lugar) {
    mundo_plano(1024, 512);
    for (float zoom : {1.0f, 4.0f, 16.0f}) {
        CASE("zoom " << zoom);
        g_minimap.world_zoom = zoom;
        g_minimap.world_pan_x = 300.0f;
        g_minimap.world_pan_y = 200.0f;
        const ui::VistaMapa v = ui::vista_do_mapa(1280, 720, 1.0f);
        CHECK_NEAR(v.k, 1920.0f / 1024.0f * zoom, 0.001f);
        const Vector2 p = v.tela(310.5f, 190.5f), c = v.coluna(p.x, p.y);
        CHECK_NEAR(c.x, 310.5f, 0.01f);
        CHECK_NEAR(c.y, 190.5f, 0.01f);
    }
}

TEST(mapa, zoom_mantem_a_coluna_sob_o_cursor) {
    mundo_plano(1024, 512);
    g_minimap.world_zoom = 4.0f;
    const Vector2 mouse{1400.0f, 300.0f};
    const ui::VistaMapa antes = ui::vista_do_mapa(1920, 1080, 1.0f);
    const Vector2 alvo = antes.coluna(mouse.x, mouse.y);
    ui::mapa_zoom_no_cursor(3.0f, mouse, 1920, 1080);
    CHECK(g_minimap.world_zoom > 4.0f);
    const Vector2 depois = ui::vista_do_mapa(1920, 1080, 1.0f).coluna(mouse.x, mouse.y);
    CHECK_NEAR(depois.x, alvo.x, 0.05f);
    CHECK_NEAR(depois.y, alvo.y, 0.05f);
    ui::mapa_zoom_no_cursor(100.0f, mouse, 1920, 1080);
    CHECK_NEAR(g_minimap.world_zoom, g_map_cfg.world_map_zoom_max, 0.001f);
}

TEST(mapa, marcador_coloca_remove_e_limita) {
    mundo_plano(1024, 512);
    add_waypoint(100, 100);
    add_waypoint(101, 100);   // ja' ha' um ali
    CHECK_EQ((int)g_minimap.waypoints.size(), 1);
    remove_nearest_waypoint(400, 400);
    CHECK_EQ((int)g_minimap.waypoints.size(), 1);
    remove_nearest_waypoint(101, 100);
    CHECK_EQ((int)g_minimap.waypoints.size(), 0);
    for (int i = 0; i < g_map_cfg.max_waypoints + 5; ++i) add_waypoint(10 + i * 10, 50);
    CHECK_EQ((int)g_minimap.waypoints.size(), g_map_cfg.max_waypoints);
    clear_all_waypoints();
    CHECK(g_minimap.waypoints.empty());
}

TEST(mapa, textura_refaz_so_o_que_mudou) {
    mundo_plano(256, 128);
    CHECK_EQ(ui::mapa_textura_garantir(0, 0, 255, 127), 256 * 128);
    CHECK_EQ(ui::mapa_textura_atualizar(1 << 20), 0);
    const Color antes = ui::mapa_textura_pixel(98, 98), longe = ui::mapa_textura_pixel(200, 60);
    g_world->set_height(100, 100, 30);
    CHECK_EQ(ui::mapa_textura_atualizar(1 << 20), 25);   // a coluna e os vizinhos que o sombreado le
    CHECK(ui::mapa_textura_pixel(98, 100).r != antes.r);
    CHECK_EQ((int)ui::mapa_textura_pixel(200, 60).r, (int)longe.r);
    g_world->set(63, 63, Block::Coal);   // no canto de um bloco da textura
    CHECK_EQ(ui::mapa_textura_atualizar(1 << 20), 25);
}

TEST(mapa, nevoa_escurece_o_inexplorado) {
    mundo_plano(128, 128);
    g_minimap.explored.assign(128 * 128, 0);
    for (int y = 0; y < 128; ++y) {
        for (int x = 0; x < 64; ++x) g_minimap.explored[y * 128 + x] = 255;
    }
    ui::mapa_textura_nevoa(true);
    ui::mapa_textura_garantir(0, 0, 127, 127);
    CHECK(ui::mapa_textura_pixel(100, 60).r * 3 < ui::mapa_textura_pixel(30, 60).r);
    ui::mapa_textura_nevoa(false);
}

TEST(mapa, construcao_navega_por_categoria_e_modulo) {
    mundo_plano(128, 128);
    g_show_build_menu = true;
    g_build_menu_selection = 0;
    tocar(KEY_D);
    CHECK(kBuildables[g_build_menu_selection].category == BuildCategory::LifeSupport);
    const int primeiro = g_build_menu_selection;
    tocar(KEY_W);   // da' a volta
    CHECK(kBuildables[g_build_menu_selection].category == BuildCategory::LifeSupport);
    CHECK(g_build_menu_selection != primeiro);
    tocar(KEY_S);
    CHECK_EQ(g_build_menu_selection, primeiro);
    tocar(KEY_A);
    tocar(KEY_A);
    CHECK(kBuildables[g_build_menu_selection].category == BuildCategory::Terraforming);
}

TEST(mapa, sem_recurso_nao_constroi) {
    mundo_plano(128, 128);
    g_build_slots.clear();
    g_construction_queue.clear();
    g_build_slots.push_back({20, 20, Block::Air, "Slot"});
    g_unlocks.solar_unlocked = true;
    g_inventory.fill(0);
    CHECK(construir_modulo(Block::SolarPanel) == ResultadoObra::SemRecursos);
    CHECK(g_construction_queue.empty());

    g_inventory.fill(500);
    CHECK(construir_modulo(Block::SolarPanel) == ResultadoObra::Iniciada);
    CHECK_EQ((int)g_construction_queue.size(), 1);
    CHECK_EQ(g_inventory[(int)Block::Iron], 500 - get_module_cost(Block::SolarPanel).iron);
    CHECK(construir_modulo(Block::SolarPanel) == ResultadoObra::JaEmObra);
}
