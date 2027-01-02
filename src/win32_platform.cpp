#include "ui/map_screen.h"
#include "ui/map_texture.h"
#include "win32_platform.h"

#include "app_options.h"
#include "game_clock.h"
#include "input.h"
#include "raylib_platform.h"
#include "math_core.h"
#include "world.h"
#include "player_physics.h"
#include "player_visual.h"
#include "vehicle/rover.h"
#include "prop_models.h"
#include "game_state.h"
#include "config_types.h"
#include "config_io.h"
#include "user_paths.h"
#include "world_slots.h"
#include "save_load.h"
#include "ui/menu_state.h"
#include "ui/ui_canvas.h"
#include "gfx/gfx.h"
#include "camera.h"
#include "campaign/campaign.h"
#include "campaign/helena.h"
#include "creatures.h"
#include "version.h"

#include "textures.h"
#include "font.h"
#include "audio.h"
#include "rumble.h"
#include "ui_hud.h"             // g_hud_pointer_over_elements / hud_elements_scroll_by (roda na barra)
#include "lighting.h"
#include "terrain/terrain.h"

#include <cstdio>

// ============= Platform Layer (raylib main loop) =============
// Migrated from Win32 (WindowProc/WinMain/WGL context setup) to raylib's InitWindow()/
// WindowShouldClose()/CloseWindow(). See win32_platform.h for the high-level description.

// g_quit/g_cam_pos/g_mouse_x/g_mouse_y/g_mouse_left_clicked/g_minimap/g_map_cfg are owned by
// main.cpp (already non-static there for other extracted modules) - this file gets them via
// its own local extern declarations, same pattern used throughout this codebase's extraction
// stages. g_state/g_camera/g_player/g_world/g_physics_cfg-style globals are NOT re-declared
// here: game_state.h/camera.h/player_physics.h/world.h already supply real (non-forward)
// extern declarations for g_state/g_camera/g_player/g_world.
extern bool g_quit;
extern Vec2 g_cam_pos;
extern int g_mouse_x;
extern int g_mouse_y;
extern bool g_mouse_left_clicked;
extern bool g_mouse_right_clicked;
extern MiniMapRuntime g_minimap;
extern MapConfig g_map_cfg;
extern GameSettings g_settings;
extern bool g_show_build_menu;

// kWorldWidth/kWorldHeight agora vem de world.h (era uma copia local aqui).

// ============= Mouse / keyboard polling (raylib) =============
// Migrated from WindowProc's WM_MOUSEWHEEL/WM_MBUTTONDOWN/WM_MBUTTONUP/WM_MOUSEMOVE/
// WM_LBUTTONDOWN/WM_RBUTTONDOWN handlers, which used to run per Win32 message; raylib has no
// message loop, so this runs once per frame instead, polling raylib's input state directly.
// The WM_KEYDOWN handler's "ESC quits from the Menu state" branch was NOT ported: it was
// already fully duplicated by ui_menu.cpp's update_menu_input() Menu-state block
// ("if (esc_pressed) { g_quit = true; return true; }"), which update_game() still calls every
// frame - so dropping the WindowProc copy loses no behavior.
static void process_input_events() {
    // Mouse wheel: raylib's GetMouseWheelMove() returns ~1.0 per notch, versus Win32's
    // GET_WHEEL_DELTA_WPARAM which returned ~120 per notch - the old 0.001f (map zoom) and
    // 0.005f (camera distance) multipliers are rescaled ~120x here (0.001*120=0.12,
    // 0.005*120=0.6) to preserve the same real-world zoom/distance change per wheel notch.
    float wheel = GetMouseWheelMove();
    if (wheel != 0.0f) {
        // Cursor sobre a barra de elementos: a roda ROLA A BARRA (13 elementos, 6 visiveis) em vez
        // de dar zoom na camera. Precisa vir antes dos outros dois ramos, senao a roda seria sempre
        // consumida pelo zoom e a rolagem so' funcionaria pelas setas.
        if (g_hud_pointer_over_elements) {
            hud_elements_scroll_by(wheel > 0.0f ? -1 : 1);
        } else if (g_minimap.world_map_open) {
            ui::mapa_zoom_no_cursor(wheel, GetMousePosition(), GetScreenWidth(), GetScreenHeight());
        } else {
            g_camera.distance -= wheel * 0.6f;
            g_camera.distance = std::clamp(g_camera.distance, g_camera.min_distance, g_camera.max_distance);
        }
    }

    // Mouse-look so enquanto o botao do meio (scroll) estiver pressionado - pedido explicito
    // do usuario apos testar a variante "sempre ativo" (girava a camera mesmo sem clicar,
    // o que ele nao queria). O cursor fica escondido e preso no centro so durante o clique.
    // "Girar camera sempre" (desligado por padrao) e' a unica outra forma, e solta o cursor nos menus.
    const bool always = g_settings.mouse_look_always && !g_show_build_menu && !g_minimap.world_map_open;
    const bool capture = g_state == GameState::Playing && (always || IsMouseButtonDown(MOUSE_BUTTON_MIDDLE));
    input_capture_view(capture);

    if (capture && !input_mouse_captured()) {   // mirando, quem gira e' aim_camera
        Vector2 delta = GetMouseDelta();
        // Rotacionar camera (mouse direita = camera gira direita) - mesma matematica de
        // sensitivity de antes.
        g_camera.yaw += delta.x * g_camera.sensitivity;
        extern CameraConfig g_camera_cfg;
        // Sensibilidade vertical vem do config (g_camera_cfg.pitch_sensitivity) em vez do literal 0.5
        // que estava escondido aqui - metade da horizontal, o que somado ao auto-recentrar da
        // camera fazia o olhar vertical parecer que nao funcionava.
        g_camera.pitch -= delta.y * g_camera.sensitivity * g_camera_cfg.pitch_sensitivity * (g_settings.invert_y ? -1.0f : 1.0f);

        g_camera.pitch = std::clamp(g_camera.pitch, g_camera.min_pitch, g_camera.max_pitch);

        while (g_camera.yaw >= 360.0f) g_camera.yaw -= 360.0f;
        while (g_camera.yaw < 0.0f) g_camera.yaw += 360.0f;
    }

    // Sempre atualiza posicao do mouse (equivalente ao antigo WM_MOUSEMOVE, que sempre
    // atualizava g_mouse_x/g_mouse_y mesmo fora da captura de camera).
    const Vec2 mouse_pos = mouse_position();
    g_mouse_x = (int)mouse_pos.x;
    g_mouse_y = (int)mouse_pos.y;

    // Clique esquerdo/direito - flags de single-frame consumidos por update_game()/render_hud().
    if (IsMouseButtonPressed(MOUSE_BUTTON_LEFT)) {
        g_mouse_left_clicked = true;
    }
    if (IsMouseButtonPressed(MOUSE_BUTTON_RIGHT)) {
        g_mouse_right_clicked = true;
    }
}

// ============= A janela saiu da frente =============
// Minimizada, a raylib fica presa dentro de PollInputEvents() e o jogo nao roda: a vibracao e' zerada e a perda do
// foco e' anotada no proprio aviso da GLFW (que vem dentro da raylib), antes de o laco parar.
struct GLFWwindow;
using GlfwWindowFlag = void (*)(GLFWwindow*, int);
extern "C" GLFWwindow* glfwGetCurrentContext(void);
extern "C" GlfwWindowFlag glfwSetWindowFocusCallback(GLFWwindow*, GlfwWindowFlag);
extern "C" GlfwWindowFlag glfwSetWindowIconifyCallback(GLFWwindow*, GlfwWindowFlag);

static GlfwWindowFlag g_raylib_focus = nullptr, g_raylib_iconify = nullptr;

static void window_left() {
    input_focus_dropped();
    rumble_stop();
}

static void on_window_focus(GLFWwindow* window, int focused) {
    if (g_raylib_focus) g_raylib_focus(window, focused);
    if (!focused) window_left();
}

static void on_window_iconify(GLFWwindow* window, int iconified) {
    if (g_raylib_iconify) g_raylib_iconify(window, iconified);
    if (iconified) window_left();
}

static void watch_window_away() {
    GLFWwindow* window = glfwGetCurrentContext();
    g_raylib_focus = glfwSetWindowFocusCallback(window, on_window_focus);
    g_raylib_iconify = glfwSetWindowIconifyCallback(window, on_window_iconify);
}

// ============= Abertura e fechamento dos sistemas =============
void load_game_configs() {
    reload_physics_config();
    reload_terrain_config();
    reload_sky_config();
    reload_camera_config();
    reload_mining_config();
    reload_player_visual_config();
}

// Janela escondida (testes e verificacao) nunca vira tela cheia.
static void apply_video_settings() {
    if (!IsWindowReady() || IsWindowState(FLAG_WINDOW_HIDDEN)) return;
    if (IsWindowState(FLAG_BORDERLESS_WINDOWED_MODE) != g_settings.fullscreen) ToggleBorderlessWindowed();
    if (g_settings.vsync) SetWindowState(FLAG_VSYNC_HINT);
    else ClearWindowState(FLAG_VSYNC_HINT);
}

void apply_game_settings() {
    g_camera.sensitivity = g_settings.camera_sensitivity;
    g_lighting.enabled = g_settings.lighting_enabled;
    g_lighting.shadows_enabled = g_settings.lighting_shadows_enabled;
    g_lighting.bloom_intensity = g_settings.lighting_bloom_intensity;
    g_lighting.vignette_intensity = g_settings.lighting_vignette_intensity;
    apply_audio_settings(g_settings.music_volume, g_settings.music_enabled,
                          g_settings.sfx_volume, g_settings.sfx_enabled,
                          g_settings.narration_volume, g_settings.narration_enabled);
    apply_video_settings();
}

void load_game_systems(bool with_audio) {
    ui::carregar();
    draw_loading_screen(0.05f);

    // Atlas pixel-art (Minicraft/Minecraft-like) + fonte padrao da raylib.
    init_texture_atlas();
    draw_loading_screen(0.30f);
    player_visual_load();
    creatures_load();
    props_load();
    campaign::helena_load();
    init_font();
    if (with_audio) init_game_audio();
    draw_loading_screen(0.65f);

    load_game_configs();

    // GameSettings (sensibilidade/brilho/iluminacao/audio) - unico config desta lista que o
    // jogador altera em jogo e espera que persista entre sessoes (antes, resetava sempre pro
    // padrao - "o jogo nao guarda minhas configuracoes"). Aplica nos sistemas de verdade
    // (camera/iluminacao/audio) logo em seguida, ja que cada um guarda sua PROPRIA copia
    // "ao vivo" desses valores (g_camera.sensitivity, g_lighting.*, o estado interno de
    // audio.cpp) - reload_game_settings() so' preenche g_settings, nao empurra sozinho.
    reload_game_settings(true);
    apply_game_settings();
}

void unload_game_systems() {
    rumble_stop();
    delete g_world;
    g_world = nullptr;

    props_unload();
    campaign::helena_unload();
    campaign::world_events_unload();
    creatures_unload();       // antes: player_visual_unload() fecha tambem os shaders dos modelos
    terrain::shutdown();
    rover::unload();
    player_visual_unload();
    ui::descarregar_fundo();
    ui::mapa_textura_descarregar();
    ui::descarregar();
    gfx::shutdown();
    shutdown_game_audio();
    CloseWindow();
}

// ============= O jogo =============
int run_game(const AppOptions& options) {
    // FLAG_WINDOW_RESIZABLE precisa ser setado ANTES de InitWindow() - por padrao a raylib
    // cria uma janela de tamanho fixo (diferente da janela Win32 original, que era
    // redimensionavel via WS_OVERLAPPEDWINDOW).
    SetConfigFlags(FLAG_WINDOW_RESIZABLE);
    InitWindow(options.width, options.height, kGameName);   // nome vem de version.h (fonte unica)
    SetWindowMinSize(640, 360);
    // raylib por padrao trata ESC como "tecla de saida" (WindowShouldClose() vira true na
    // hora) - isso corria em paralelo com o nosso proprio tratamento de ESC (abrir o menu de
    // pausa, main.cpp), entao a janela fechava no mesmo aperto de tecla antes do menu
    // aparecer. Desliga esse atalho embutido - fechar o jogo agora so' acontece via g_quit
    // (botao "Sair" do menu principal).
    SetExitKey(KEY_NULL);
    watch_window_away();
    load_game_systems(true);

    // Saves e settings agora vivem em %APPDATA%\TerraForm\ (ver user_paths.h). Antes ficavam no
    // diretorio de trabalho do processo, entao quem ja jogava tem um "save_slot0.tf2d" em
    // BuildAgent\ ou ao lado do exe - move para o mundo 1 antes de qualquer coisa ler slots.
    // Com --data-dir nao: levaria o mundo antigo do jogador para uma pasta que costuma ser temporaria.
    if (!user_data_dir_is_custom()) migrate_legacy_save();
    log_line("--- inicio de sessao --- dados do jogador em '%s'", user_data_dir().c_str());
    if (options.has_seed) fix_world_seed(options.seed);

    // The title screen uses lightweight artwork. A world is allocated only
    // when the player starts or loads a session.
    g_state = GameState::Menu;

    if (!options.load_path.empty()) {
        block_saving();
        if (!load_game(options.load_path.c_str())) {
            std::fprintf(stderr, "TERRAFORMA: nao foi possivel abrir o save %s\n", options.load_path.c_str());
            unload_game_systems();
            return 1;
        }
        g_state = GameState::Playing;
    }

    // Main loop - raylib's own GetFrameTime() replaces the old manual QueryPerformanceCounter
    // delta-time timing (idiomatic raylib, removes another chunk of Win32-specific code).
    while (!WindowShouldClose() && !g_quit) {
        float dt = std::clamp(game_frame_time(), 0.0001f, 0.1f); // Clamp to avoid huge jumps

        process_input_events();

        // Update
        update_game(dt);
        update_game_audio(dt);

        // Render
        BeginDrawing();
        render_world(GetScreenWidth(), GetScreenHeight());
        EndDrawing();
    }

    unload_game_systems();
    return 0;
}
