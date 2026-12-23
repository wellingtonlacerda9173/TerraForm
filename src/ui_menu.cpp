#include "ui_menu.h"

#include "raylib_platform.h"
#include "math_core.h"
#include "blocks.h"
#include "game_state.h"
#include "input.h"
#include "session_state.h"
#include "world.h"
#include "player_physics.h"
#include "modules_building.h"
#include "items_particles.h"
#include "save_load.h"
#include "font.h"
#include "render_primitives.h"
#include "camera.h"
#include "lighting.h"
#include "audio.h"
#include "config_io.h"
#include "world_slots.h"
#include "version.h"
#include "frontend_art.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

// ============= Menu System (Paused / Main Menu / Dead / Settings) =============
// Extracted verbatim from main.cpp's render_world()/update_game() - see ui_menu.h for the
// full extraction-stage description.
//
// g_alerts/g_day_time/g_shooting_stars are owned by main.cpp (already non-static there for
// other extracted modules) - this file gets them via its own local extern declarations, same
// pattern as g_alerts in modules_building.cpp/player_physics.cpp and g_day_time in
// minimap.cpp/sky.cpp/lighting.cpp/ui_hud.cpp/modules_building.cpp/save_load.cpp.
//
// g_cam_pos/g_mouse_x/g_mouse_y/g_mouse_left_clicked were already non-static in main.cpp
// before this stage (save_load.cpp and ui_hud.cpp needed them respectively) - this file just
// adds its own extern declarations for the same globals, same pattern as those files.
//
// g_settings/g_settings_selection/g_pause_selection/g_menu_selection/g_quit lost "static" in
// main.cpp for this stage: they used to only be touched by main.cpp's own menu render/input
// code (now moved here), so this is the first cross-translation-unit use of each - same
// reasoning as every other "lost static" comment in this codebase's extraction stages.
extern std::vector<Alert> g_alerts;
extern float g_day_time;
extern std::vector<ShootingStar> g_shooting_stars;
extern Vec2 g_cam_pos;
extern int g_mouse_x;
extern int g_mouse_y;
extern bool g_mouse_left_clicked;
extern GameSettings g_settings;
extern int g_settings_selection;
extern int g_pause_selection;
extern int g_menu_selection;
extern bool g_quit;

// kWorldWidth/kWorldHeight agora vem de world.h, kDayLength de game_state.h (eram copias
// locais aqui - ver world.h/game_state.h pra detalhes da consolidacao).

// kColorPanelBorder: same "own copy of a compile-time-ish literal" reasoning as above - this
// is an internal-linkage (static const float[]) color-table entry defined in main.cpp
// ("SISTEMA DE CORES CENTRALIZADO"), so this file keeps its own identical copy of just the one
// entry the moved Settings-menu code actually uses, rather than changing main.cpp's existing
// linkage for a purely cosmetic constant table - same pattern as ui_hud.cpp's kColorHp etc.
static const float kColorPanelBorder[] = {0.30f, 0.55f, 0.85f, 0.90f}; // Borda azul

static void render_title_screen(int width, int height) {
    draw_frontend_backdrop(width, height);
    bool wide = width >= 760 && height >= 440;
    float panel_w = wide ? std::min(390.0f, width * 0.34f) : std::min(360.0f, width - 40.0f);
    float x = wide ? width * 0.60f : (width - panel_w) * 0.5f;
    float y = wide ? height * 0.22f : height * 0.10f;
    auto label = [](const char* text, float x, float y, float size, Color color) {
        DrawTextEx(GetFontDefault(), text, Vector2{x, y}, size, 1.0f, color);
    };
    Color accent{79, 205, 224, 255};
    if (wide) {
        label("01 / MARTE", width * 0.08f, height * 0.10f, 18, accent);
        label("SUPERFICIE PLANETARIA", width * 0.08f, height * 0.86f, 16, Color{144, 171, 190, 255});
    }
    DrawRectangle((int)x, (int)(y - 14), (int)panel_w, 2, accent);
    label("TERRAFORMA", x, y + 5, wide ? 38 : 30, RAYWHITE);
    label("CENTRO DE OPERACOES", x, y + (wide ? 53 : 40), 15, accent);
    float by = y + (wide ? 105 : 76);
    float bh = std::clamp(height * 0.075f, 34.0f, 54.0f);
    const char* names[] = {"Novo mundo", "Carregar mundo", "Sair"};
    g_menu_selection = -1;
    for (int i = 0; i < 3; ++i) {
        float top = by + i * (bh + 9);
        bool hover = g_mouse_x >= x && g_mouse_x <= x + panel_w && g_mouse_y >= top && g_mouse_y <= top + bh;
        if (hover) g_menu_selection = i;
        DrawRectangle((int)x, (int)top, (int)panel_w, (int)bh,
                      hover ? Color{30, 66, 82, 255} : Color{19, 33, 48, 245});
        DrawRectangle((int)x, (int)top, hover ? 4 : 2, (int)bh, hover ? accent : Color{59, 91, 110, 255});
        label(names[i], x + 18, top + (bh - 20) * 0.5f, 20, RAYWHITE);
        label(">", x + panel_w - 24, top + (bh - 18) * 0.5f, 18, accent);
    }
    if (g_toast_time > 0.0f) label(g_toast.c_str(), x, by + 3 * (bh + 9) + 8, 16, accent);
    label(kGameNameVersion, 18, height - 28.0f, 14, Color{133, 159, 178, 255});
}

// ============= Rendering =============
// Extracted verbatim from main.cpp's render_world() (original lines ~1715-1974): the
// darkened-background overlay, the inline draw_menu_button()/mouse_in_rect() lambdas, the
// Paused-menu button list + hardcoded controls text, the Main-Menu button list, the
// death-screen text, and the Settings panel (graphics/audio/gameplay rows). Only the
// projection/HUD-adjacent overlay drawing moved here; the build menu and the victory/alerts/
// world-map overlay that render_world() draws right after this block stay inline in main.cpp.
void render_menus(int win_w, int win_h) {
    if (g_state == GameState::Menu) {
        render_title_screen(win_w, win_h);
        return;
    }
    if (g_state == GameState::Paused || g_state == GameState::Menu) {
        // Fundo escurecido
        render_quad(0.0f, 0.0f, (float)win_w, (float)win_h, 0.0f, 0.0f, 0.0f, g_state == GameState::Paused ? 0.55f : 0.70f);

        // Shared button styling for the title and pause screens.
        auto draw_menu_button = [&](float x, float y, float w, float h, const std::string& text, bool hovered, bool enabled = true) {
            render_quad(x, y, w, h, hovered && enabled ? 0.12f : 0.07f,
                        hovered && enabled ? 0.25f : 0.12f, hovered && enabled ? 0.32f : 0.17f, 0.98f);
            render_quad(x, y, hovered ? 4.0f : 2.0f, h, 0.35f, 0.77f, 0.86f, hovered ? 1.0f : 0.55f);
            render_quad(x, y, w, 1.0f, 0.35f, 0.77f, 0.86f, hovered ? 0.8f : 0.25f);
            float tw = estimate_text_w_px(text);
            draw_text(x + (w - tw) * 0.5f, y + h * 0.5f + 5.0f, text,
                      enabled ? 0.92f : 0.48f, enabled ? 0.96f : 0.52f, enabled ? 0.98f : 0.56f, 1.0f);
        };


        // Verifica se mouse esta sobre um retangulo
        auto mouse_in_rect = [&](float x, float y, float w, float h) -> bool {
            return g_mouse_x >= x && g_mouse_x <= x + w && g_mouse_y >= y && g_mouse_y <= y + h;
        };

        if (g_state == GameState::Paused) {
            // === MENU DE PAUSA ESTILO MINECRAFT ===
            float btn_w = 280.0f;
            float btn_h = 40.0f;
            float btn_gap = 8.0f;
            float start_y = win_h * 0.22f;
            float center_x = win_w * 0.5f - btn_w * 0.5f;

            // Titulo "Jogo Pausado"
            std::string title = "Jogo Pausado";
            float title_w = estimate_text_w_px(title);
            draw_text(win_w * 0.5f - title_w * 0.5f, start_y, title, 1.0f, 1.0f, 1.0f, 1.0f);

            start_y += 50.0f;

            // Botoes do menu de pausa
            struct PauseButton { std::string text; int id; };
            PauseButton buttons[] = {
                {"Continuar", 0},
                {"Salvar Jogo", 1},
                {"Carregar Jogo", 2},
                {"Configuracoes", 3},
                {"Menu Principal", 4}
            };

            g_pause_selection = -1;  // Reset selection

            for (int i = 0; i < 5; ++i) {
                float by = start_y + i * (btn_h + btn_gap);
                bool hovered = mouse_in_rect(center_x, by, btn_w, btn_h);
                if (hovered) g_pause_selection = buttons[i].id;
                draw_menu_button(center_x, by, btn_w, btn_h, buttons[i].text, hovered);
            }

            // Separador
            start_y += 5 * (btn_h + btn_gap) + 15.0f;
            render_quad(center_x, start_y, btn_w, 2.0f, 0.5f, 0.5f, 0.55f, 0.6f);

            // Controles (texto menor)
            start_y += 15.0f;
            draw_text(center_x, start_y, "CONTROLES:", 0.75f, 0.80f, 0.90f, 0.90f);
            start_y += 22.0f;
            draw_text(center_x, start_y, "WASD - Mover", 0.65f, 0.65f, 0.70f, 0.85f);
            start_y += 18.0f;
            draw_text(center_x, start_y, "Espaco - Pular  |  Shift - Correr", 0.65f, 0.65f, 0.70f, 0.85f);
            start_y += 18.0f;
            draw_text(center_x, start_y, "Segurar Scroll - Rotacionar Camera", 0.65f, 0.65f, 0.70f, 0.85f);
            start_y += 18.0f;
            draw_text(center_x, start_y, "Rolar Scroll - Zoom  |  1-9 - Selecionar Item", 0.65f, 0.65f, 0.70f, 0.85f);
            start_y += 18.0f;
            draw_text(center_x, start_y, "Esquerdo - Minerar  |  Direito - Construir", 0.65f, 0.65f, 0.70f, 0.85f);
            start_y += 18.0f;
            draw_text(center_x, start_y, "P - Fabricar Pistola de Laser", 0.65f, 0.65f, 0.70f, 0.85f);
            start_y += 18.0f;
            draw_text(center_x, start_y, "Clique no icone dela na hotbar - equipar/desequipar", 0.65f, 0.65f, 0.70f, 0.85f);

        }
    }

    // Death screen
    if (g_state == GameState::Dead) {
        render_quad(0.0f, 0.0f, (float)win_w, (float)win_h, 0.15f, 0.0f, 0.0f, 0.75f);
        std::string title = "VOCE MORREU";
        draw_text(win_w * 0.5f - estimate_text_w_px(title) * 0.5f, win_h * 0.35f, title, 0.95f, 0.25f, 0.25f, 0.98f);
        draw_text(win_w * 0.5f - estimate_text_w_px(g_toast) * 0.5f, win_h * 0.35f + 40.0f, g_toast, 0.90f, 0.90f, 0.90f, 0.95f);
        draw_text(win_w * 0.5f - 100.0f, win_h * 0.35f + 90.0f, "Enter - Novo Jogo", 0.90f, 0.90f, 0.90f, 0.95f);
        draw_text(win_w * 0.5f - 100.0f, win_h * 0.35f + 115.0f, "Esc - Menu Principal", 0.90f, 0.90f, 0.90f, 0.95f);
    }

    // Settings menu
    if (g_state == GameState::Settings) {
        render_quad(0.0f, 0.0f, (float)win_w, (float)win_h, 0.0f, 0.0f, 0.0f, 0.85f);

        float menu_w = 480.0f;
        // Altura ideal (cabe as 13 opcoes + 2 cabecalhos de secao confortavelmente) - mas
        // NUNCA passa da janela real (win_h - 20 de folga): sem esse teto, numa janela
        // menor (o jogo permite ate 360px de altura, ver SetWindowMinSize) o painel
        // simplesmente vazava pra fora da tela, cortando "Voltar" e as instrucoes no rodape.
        float menu_h = std::min(560.0f, (float)win_h - 20.0f);
        float menu_x = win_w * 0.5f - menu_w * 0.5f;
        float menu_y = std::max(10.0f, win_h * 0.5f - menu_h * 0.5f);

        // Background panel
        render_quad(menu_x, menu_y, menu_w, menu_h, 0.08f, 0.10f, 0.14f, 0.98f);
        render_quad(menu_x, menu_y, menu_w, 4.0f, kColorPanelBorder[0], kColorPanelBorder[1], kColorPanelBorder[2], 1.0f);
        render_quad(menu_x, menu_y + menu_h - 4.0f, menu_w, 4.0f, kColorPanelBorder[0], kColorPanelBorder[1], kColorPanelBorder[2], 1.0f);
        render_quad(menu_x, menu_y, 4.0f, menu_h, kColorPanelBorder[0], kColorPanelBorder[1], kColorPanelBorder[2], 1.0f);
        render_quad(menu_x + menu_w - 4.0f, menu_y, 4.0f, menu_h, kColorPanelBorder[0], kColorPanelBorder[1], kColorPanelBorder[2], 1.0f);

        std::string title = "CONFIGURACOES";
        draw_text(win_w * 0.5f - estimate_text_w_px(title) * 0.5f, menu_y + 25.0f, title, 0.95f, 0.95f, 0.95f, 1.0f);

        // row_h reduzido de 40 pra 30 (13 opcoes + 2 cabecalhos nao cabiam confortavelmente
        // no valor antigo sem o painel ficar quase do tamanho da janela inteira) - todo o
        // resto do bloco usa "row_y += row_h"/"row_h * 0.x" pra empilhar as linhas, entao
        // um unico ajuste aqui reflete em tudo.
        float row_y = menu_y + 55.0f;
        float row_h = 30.0f;
        float label_x = menu_x + 30.0f;
        float value_x = menu_x + 280.0f;

        // Opcao: Sensibilidade da Camera
        bool sel0 = (g_settings_selection == 0);
        if (sel0) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Sensibilidade Camera", sel0 ? 1.0f : 0.8f, sel0 ? 1.0f : 0.8f, sel0 ? 1.0f : 0.8f, 1.0f);
        char sens_buf[32];
        snprintf(sens_buf, sizeof(sens_buf), "< %.2f >", g_settings.camera_sensitivity);
        draw_text(value_x, row_y + 5.0f, sens_buf, kColorPanelBorder[0], kColorPanelBorder[1], kColorPanelBorder[2], 1.0f);
        row_y += row_h;

        // Opcao: Inverter Y
        bool sel1 = (g_settings_selection == 1);
        if (sel1) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Inverter Eixo Y", sel1 ? 1.0f : 0.8f, sel1 ? 1.0f : 0.8f, sel1 ? 1.0f : 0.8f, 1.0f);
        const char* invert_str = g_settings.invert_y ? "Sim" : "Nao";
        draw_text(value_x, row_y + 5.0f, invert_str, kColorPanelBorder[0], kColorPanelBorder[1], kColorPanelBorder[2], 1.0f);
        row_y += row_h;

        // Opcao: Brilho
        bool sel2 = (g_settings_selection == 2);
        if (sel2) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Brilho", sel2 ? 1.0f : 0.8f, sel2 ? 1.0f : 0.8f, sel2 ? 1.0f : 0.8f, 1.0f);
        char bright_buf[32];
        snprintf(bright_buf, sizeof(bright_buf), "< %.0f%% >", g_settings.brightness * 100.0f);
        draw_text(value_x, row_y + 5.0f, bright_buf, kColorPanelBorder[0], kColorPanelBorder[1], kColorPanelBorder[2], 1.0f);
        row_y += row_h;

        // Opcao: Escala UI
        bool sel3 = (g_settings_selection == 3);
        if (sel3) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Escala UI", sel3 ? 1.0f : 0.8f, sel3 ? 1.0f : 0.8f, sel3 ? 1.0f : 0.8f, 1.0f);
        char scale_buf[32];
        snprintf(scale_buf, sizeof(scale_buf), "< %.0f%% >", g_settings.ui_scale * 100.0f);
        draw_text(value_x, row_y + 5.0f, scale_buf, kColorPanelBorder[0], kColorPanelBorder[1], kColorPanelBorder[2], 1.0f);
        row_y += row_h;

        // === OPCOES DE ILUMINACAO (RTX FAKE) ===
        draw_text(label_x, row_y + 5.0f, "--- Iluminacao RTX ---", 0.9f, 0.75f, 0.3f, 0.9f);
        row_y += row_h * 0.7f;

        // Opcao: Iluminacao Ativada
        bool sel4 = (g_settings_selection == 4);
        if (sel4) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Iluminacao 2D", sel4 ? 1.0f : 0.8f, sel4 ? 1.0f : 0.8f, sel4 ? 1.0f : 0.8f, 1.0f);
        const char* light_str = g_lighting.enabled ? "Ativada" : "Desativada";
        draw_text(value_x, row_y + 5.0f, light_str, g_lighting.enabled ? 0.3f : 0.8f, g_lighting.enabled ? 0.9f : 0.4f, 0.3f, 1.0f);
        row_y += row_h;

        // Opcao: Sombras
        bool sel5 = (g_settings_selection == 5);
        if (sel5) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Sombras 2D", sel5 ? 1.0f : 0.8f, sel5 ? 1.0f : 0.8f, sel5 ? 1.0f : 0.8f, 1.0f);
        const char* shadow_str = g_lighting.shadows_enabled ? "Ativadas" : "Desativadas";
        draw_text(value_x, row_y + 5.0f, shadow_str, g_lighting.shadows_enabled ? 0.3f : 0.8f, g_lighting.shadows_enabled ? 0.9f : 0.4f, 0.3f, 1.0f);
        row_y += row_h;

        // Opcao: Bloom
        bool sel6 = (g_settings_selection == 6);
        if (sel6) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Bloom/Glow", sel6 ? 1.0f : 0.8f, sel6 ? 1.0f : 0.8f, sel6 ? 1.0f : 0.8f, 1.0f);
        char bloom_buf[32];
        snprintf(bloom_buf, sizeof(bloom_buf), "< %.0f%% >", g_lighting.bloom_intensity * 100.0f);
        draw_text(value_x, row_y + 5.0f, bloom_buf, kColorPanelBorder[0], kColorPanelBorder[1], kColorPanelBorder[2], 1.0f);
        row_y += row_h;

        // Opcao: Vinheta
        bool sel7 = (g_settings_selection == 7);
        if (sel7) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Vinheta", sel7 ? 1.0f : 0.8f, sel7 ? 1.0f : 0.8f, sel7 ? 1.0f : 0.8f, 1.0f);
        char vignette_buf[32];
        snprintf(vignette_buf, sizeof(vignette_buf), "< %.0f%% >", g_lighting.vignette_intensity * 100.0f);
        draw_text(value_x, row_y + 5.0f, vignette_buf, kColorPanelBorder[0], kColorPanelBorder[1], kColorPanelBorder[2], 1.0f);
        row_y += row_h;

        // === OPCOES DE AUDIO ===
        draw_text(label_x, row_y + 5.0f, "--- Audio ---", 0.9f, 0.75f, 0.3f, 0.9f);
        row_y += row_h * 0.7f;

        // Opcao: Musica Ativada
        bool sel8 = (g_settings_selection == 8);
        if (sel8) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Musica", sel8 ? 1.0f : 0.8f, sel8 ? 1.0f : 0.8f, sel8 ? 1.0f : 0.8f, 1.0f);
        const char* music_on_str = g_settings.music_enabled ? "Ligada" : "Desligada";
        draw_text(value_x, row_y + 5.0f, music_on_str, g_settings.music_enabled ? 0.3f : 0.8f, g_settings.music_enabled ? 0.9f : 0.4f, 0.3f, 1.0f);
        row_y += row_h;

        // Opcao: Volume da Musica
        bool sel9 = (g_settings_selection == 9);
        if (sel9) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Volume Musica", sel9 ? 1.0f : 0.8f, sel9 ? 1.0f : 0.8f, sel9 ? 1.0f : 0.8f, 1.0f);
        char music_vol_buf[32];
        snprintf(music_vol_buf, sizeof(music_vol_buf), "< %.0f%% >", g_settings.music_volume * 100.0f);
        draw_text(value_x, row_y + 5.0f, music_vol_buf, kColorPanelBorder[0], kColorPanelBorder[1], kColorPanelBorder[2], 1.0f);
        row_y += row_h;

        // Opcao: Efeitos Sonoros Ativados
        bool sel10 = (g_settings_selection == 10);
        if (sel10) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Efeitos Sonoros", sel10 ? 1.0f : 0.8f, sel10 ? 1.0f : 0.8f, sel10 ? 1.0f : 0.8f, 1.0f);
        const char* sfx_on_str = g_settings.sfx_enabled ? "Ligados" : "Desligados";
        draw_text(value_x, row_y + 5.0f, sfx_on_str, g_settings.sfx_enabled ? 0.3f : 0.8f, g_settings.sfx_enabled ? 0.9f : 0.4f, 0.3f, 1.0f);
        row_y += row_h;

        // Opcao: Volume dos Efeitos
        bool sel11 = (g_settings_selection == 11);
        if (sel11) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Volume Efeitos", sel11 ? 1.0f : 0.8f, sel11 ? 1.0f : 0.8f, sel11 ? 1.0f : 0.8f, 1.0f);
        char sfx_vol_buf[32];
        snprintf(sfx_vol_buf, sizeof(sfx_vol_buf), "< %.0f%% >", g_settings.sfx_volume * 100.0f);
        draw_text(value_x, row_y + 5.0f, sfx_vol_buf, kColorPanelBorder[0], kColorPanelBorder[1], kColorPanelBorder[2], 1.0f);
        row_y += row_h;

        // Opcao: Voltar
        bool sel12 = (g_settings_selection == 12);
        if (sel12) render_quad(menu_x + 10.0f, row_y - 5.0f, menu_w - 20.0f, row_h, 0.25f, 0.45f, 0.70f, 0.5f);
        draw_text(label_x, row_y + 5.0f, "Voltar", sel12 ? 1.0f : 0.8f, sel12 ? 1.0f : 0.8f, sel12 ? 1.0f : 0.8f, 1.0f);

        // Instrucoes
        draw_text(menu_x + 30.0f, menu_y + menu_h - 40.0f, "W/S: Navegar | A/D: Ajustar | Esc/Enter: Voltar | F3: Debug Lightmap", 0.6f, 0.65f, 0.70f, 0.9f);
    }
}

// ============= Input =============
// Extracted verbatim from main.cpp's update_game() (original lines ~2382-2630): the four
// "if (g_state == GameState::X) { ...; return; }" state-machine blocks for Menu/Paused/
// Settings/Dead. Every original bare "return;" inside these four blocks became "return true;"
// (this frame's input was fully handled by a menu screen - update_game() should return
// immediately, exactly as before); a final "return false;" was added after the last block
// (g_state is Playing - update_game() should fall through to its own Playing-state code).
//
// Caminho do save. Antes era o literal "save_slot0.tf2d" entregue cru a um ofstream, ou seja
// relativo ao diretorio de TRABALHO do processo: abrir o jogo por um atalho com "Iniciar em"
// diferente dava outro arquivo, e o mundo do jogador parecia ter desaparecido. Agora vem de
// world_slot_path() (em %APPDATA%\TerraForm\saves\), que e' tambem o diretorio que a Steam Cloud
// sincroniza. Uma funcao, e nao uma constante, porque o caminho depende do slot ativo.
static std::string current_save_path() { return world_slot_path(1); }


bool update_menu_input(float dt, bool esc_pressed, bool enter_pressed,
                        bool f5_pressed, bool f9_pressed, bool l_pressed, bool q_pressed) {
    (void)dt;

    if (g_state == GameState::Menu) {
        // Clique do mouse nos botoes do menu principal
        if (g_mouse_left_clicked && g_menu_selection >= 0) {
            g_mouse_left_clicked = false;
            switch (g_menu_selection) {
                case 0:  // Novo Jogo
                    start_new_world(world_seed_now());
                    return true;
                case 1:  // Carregar Jogo
                    if (load_game(current_save_path().c_str())) {
                        set_toast("Jogo carregado!");
                        g_state = GameState::Playing;
                    } else {
                        set_toast("Nenhum save encontrado.");
                    }
                    return true;
                case 2:  // Sair
                    g_quit = true;
                    return true;
            }
        }

        if (esc_pressed) {
            g_quit = true;
            return true;
        }
        if (enter_pressed) {
            start_new_world(world_seed_now());
            return true;
        }
        if (l_pressed || f9_pressed) {
            if (load_game(current_save_path().c_str())) {
                set_toast("Jogo carregado!");
                g_state = GameState::Playing;
            } else {
                set_toast("Nenhum save encontrado.");
            }
            return true;
        }
        return true;
    }

    if (g_state == GameState::Paused) {
        // Clique do mouse nos botoes do menu de pausa
        if (g_mouse_left_clicked && g_pause_selection >= 0) {
            g_mouse_left_clicked = false;
            switch (g_pause_selection) {
                case 0:  // Continuar
                    g_state = GameState::Playing;
                    return true;
                case 1:  // Salvar Jogo
                    if (save_game(current_save_path().c_str())) set_toast("Jogo salvo!");
                    else set_toast("Falha ao salvar!");
                    return true;
                case 2:  // Carregar Jogo
                    if (load_game(current_save_path().c_str())) {
                        set_toast("Jogo carregado!");
                        g_state = GameState::Playing;
                    } else {
                        set_toast("Falha ao carregar!");
                    }
                    return true;
                case 3:  // Configuracoes
                    g_state = GameState::Settings;
                    g_settings_selection = 0;
                    return true;
                case 4:  // Menu Principal
                    g_state = GameState::Menu;
                    return true;
            }
        }

        if (esc_pressed) {
            g_state = GameState::Playing;
            return true;
        }
        if (q_pressed) {
            g_state = GameState::Menu;
            return true;
        }
        // Tecla 'O' abre configuracoes
        if (key_down(KEY_O)) {
            static bool o_was_pressed = false;
            SESSION_STATE(o_was_pressed);
            if (!o_was_pressed) {
                g_state = GameState::Settings;
                g_settings_selection = 0;
                o_was_pressed = true;
            }
        } else {
            static bool o_was_pressed = false;
            o_was_pressed = false;
        }
        if (f5_pressed) {
            if (save_game(current_save_path().c_str())) set_toast("Jogo salvo!");
            else set_toast("Falha ao salvar!");
            return true;
        }
        if (f9_pressed) {
            if (load_game(current_save_path().c_str())) {
                set_toast("Jogo carregado!");
                g_state = GameState::Playing;
            } else {
                set_toast("Falha ao carregar!");
            }
            return true;
        }
        return true;
    }

    // Menu de configuracoes
    if (g_state == GameState::Settings) {
        static bool key_w_held = false;
        static bool key_s_held = false;
        static bool key_a_held = false;
        static bool key_d_held = false;
        SESSION_STATE(key_w_held);
        SESSION_STATE(key_s_held);
        SESSION_STATE(key_a_held);
        SESSION_STATE(key_d_held);

        bool w_now = key_down(KEY_W);
        bool s_now = key_down(KEY_S);
        bool a_now = key_down(KEY_A);
        bool d_now = key_down(KEY_D);

        // Navegar para cima
        if (w_now && !key_w_held) {
            g_settings_selection = (g_settings_selection - 1 + 13) % 13;
        }
        key_w_held = w_now;

        // Navegar para baixo
        if (s_now && !key_s_held) {
            g_settings_selection = (g_settings_selection + 1) % 13;
        }
        key_s_held = s_now;

        // F3 para debug lightmap
        static bool f3_held = false;
        SESSION_STATE(f3_held);
        bool f3_now = key_down(KEY_F3);
        if (f3_now && !f3_held) {
            g_debug_lightmap = !g_debug_lightmap;
        }
        f3_held = f3_now;

        // Ajustar valores
        float delta = 0.0f;
        if (a_now && !key_a_held) delta = -1.0f;
        if (d_now && !key_d_held) delta = 1.0f;
        key_a_held = a_now;
        key_d_held = d_now;

        if (delta != 0.0f) {
            switch (g_settings_selection) {
                case 0: // Sensibilidade
                    g_settings.camera_sensitivity = std::clamp(g_settings.camera_sensitivity + delta * 0.02f, 0.05f, 0.5f);
                    g_camera.sensitivity = g_settings.camera_sensitivity;
                    break;
                case 1: // Inverter Y
                    g_settings.invert_y = !g_settings.invert_y;
                    break;
                case 2: // Brilho
                    g_settings.brightness = std::clamp(g_settings.brightness + delta * 0.1f, 0.5f, 1.5f);
                    break;
                case 3: // Escala UI
                    g_settings.ui_scale = std::clamp(g_settings.ui_scale + delta * 0.1f, 0.75f, 1.5f);
                    break;
                case 4: // Iluminacao 2D
                    g_lighting.enabled = !g_lighting.enabled;
                    g_settings.lighting_enabled = g_lighting.enabled;
                    break;
                case 5: // Sombras
                    g_lighting.shadows_enabled = !g_lighting.shadows_enabled;
                    g_settings.lighting_shadows_enabled = g_lighting.shadows_enabled;
                    break;
                case 6: // Bloom
                    g_lighting.bloom_intensity = std::clamp(g_lighting.bloom_intensity + delta * 0.1f, 0.0f, 1.0f);
                    g_lighting.bloom_enabled = (g_lighting.bloom_intensity > 0.0f);
                    g_settings.lighting_bloom_intensity = g_lighting.bloom_intensity;
                    break;
                case 7: // Vinheta
                    g_lighting.vignette_intensity = std::clamp(g_lighting.vignette_intensity + delta * 0.1f, 0.0f, 0.6f);
                    g_settings.lighting_vignette_intensity = g_lighting.vignette_intensity;
                    break;
                case 8: // Musica Ativada
                    g_settings.music_enabled = !g_settings.music_enabled;
                    break;
                case 9: // Volume Musica - passo de 2% (pedido do jogador, os 10% de antes
                    // eram grosso demais pra ajuste fino).
                    g_settings.music_volume = std::clamp(g_settings.music_volume + delta * 0.02f, 0.0f, 1.0f);
                    break;
                case 10: // Efeitos Sonoros Ativados
                    g_settings.sfx_enabled = !g_settings.sfx_enabled;
                    break;
                case 11: // Volume Efeitos - mesmo passo de 2% do Volume Musica acima.
                    g_settings.sfx_volume = std::clamp(g_settings.sfx_volume + delta * 0.02f, 0.0f, 1.0f);
                    break;
                case 12: // Voltar
                    break;
            }
            if (g_settings_selection >= 8 && g_settings_selection <= 11) {
                apply_audio_settings(g_settings.music_volume, g_settings.music_enabled,
                                      g_settings.sfx_volume, g_settings.sfx_enabled);
            }
            // Persiste QUALQUER mudanca nesta tela (sensibilidade/brilho/iluminacao/audio) -
            // pedido do jogador: "o jogo nao guarda minhas configuracoes". Antes disso nada
            // em GameSettings sobrevivia a um reinicio do processo.
            if (g_settings_selection != 12) {
                save_game_settings();
            }
        }

        // ESC ou Enter no "Voltar" fecha o menu
        if (esc_pressed || (enter_pressed && g_settings_selection == 12)) {
            g_state = GameState::Paused;
            return true;
        }
        return true;
    }

    if (g_state == GameState::Dead) {
        // Death screen - wait for Enter to start new game
        if (enter_pressed) {
            start_new_world(world_seed_now());
            set_toast("Novo jogo!");
            return true;
        }
        if (esc_pressed) {
            g_state = GameState::Menu;
            return true;
        }
        return true;
    }

    return false;
}
