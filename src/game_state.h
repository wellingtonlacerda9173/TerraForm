#pragma once

// NOTE: same cross-cutting-header constraint as config_types.h (see its comment) - this
// file is included by both raylib-migrated and legacy files, so it must stick to plain STL
// includes rather than platform.h/raylib_platform.h.
#include <string>
#include <vector>
#include <cstdint>
#include "blocks.h"     // Block (used by CollectPopup / add_collect_popup)

// ============= Game State / Feedback / Onboarding =============
// Extracted verbatim from main.cpp (original lines ~60-65, 93-157, 1550-1659): the
// GameState enum + g_state, the toast/screen-flash/collect-popup/unlock-popup feedback
// globals and functions, the onboarding tip system, and the small xorshift32 RNG helpers
// used throughout gameplay/particle code.
//
// Alert, UnlockProgress and GameSettings struct DEFINITIONS also move here (they were
// textually interleaved with the feedback structs in main.cpp's global-state block), but
// their instances (g_alerts, g_unlocks, g_settings) stay defined in main.cpp: those
// globals are read/written extensively by alert/build/settings-menu logic elsewhere in
// main.cpp, not by this feedback subsystem, so moving the instances is out of scope for
// this stage.

// Duracao de um ciclo dia/noite completo, em segundos reais. Era duplicada como um literal
// static constexpr separado em main.cpp/sky.cpp/lighting.cpp/minimap.cpp/modules_building.cpp/
// ui_menu.cpp (6 copias identicas) - consolidada aqui numa unica fonte, ja que game_state.h ja
// e incluido (direta ou transitivamente) por todos esses arquivos.
static constexpr float kDayLength = 240.0f; // segundos (era 150 - mais tempo pra ver o ceu noturno)

// ---- Unlock progress (g_unlocks instance stays owned by main.cpp) ----
struct UnlockProgress {
    int total_stone = 0;
    int total_iron = 0;
    int total_coal = 0;
    int total_copper = 0;
    int total_wood = 0;
    // Rebalanceamento de unlock: os thresholds antigos nunca checavam esses 5 recursos
    // mesmo quando o modulo realmente precisa deles (ex. Extrator de Agua precisa de
    // gelo/metal, mas o unlock so olhava pedra) - ver get_unlock_requirement().
    int total_ice = 0;
    int total_crystal = 0;
    int total_metal = 0;
    int total_organic = 0;
    int total_components = 0;

    bool solar_unlocked = false;
    bool water_extractor_unlocked = false;
    bool o2_generator_unlocked = false;
    bool greenhouse_unlocked = false;
    bool co2_factory_unlocked = false;
    bool habitat_unlocked = false;
    bool terraformer_unlocked = false;
};

// ---- Onboarding state (g_onboarding instance now owned by game_state.cpp) ----
struct OnboardingState {
    bool shown_first_move = false;
    bool shown_first_mine = false;
    bool shown_first_collect = false;
    bool shown_first_build_menu = false;
    bool shown_first_unlock = false;
    bool shown_return_to_base = false;
    bool shown_low_oxygen = false;
    bool shown_low_water = false;
    bool shown_pulse = false;
    bool shown_rover = false;
    bool shown_charge = false;
    float tip_timer = 0.0f;        // Timer para mostrar dicas
    std::string current_tip = "";  // Dica atual
    std::string tecla;             // tecla que a dica mostra
};

// ---- Accessibility settings (g_settings instance stays owned by main.cpp) ----
struct GameSettings {
    float ui_scale = 1.0f;           // 0.75 - 1.5
    float camera_sensitivity = 0.30f; // Deve casar com GameCamera::sensitivity (camera.h) - senao abrir o menu de Config e mexer no slider reseta a sensibilidade de volta pro valor antigo
    bool invert_y = false;
    float brightness = 1.0f;
    float contrast = 1.0f;

    // Audio - ver audio.h/.cpp (apply_audio_settings() empurra estes valores pro
    // Music/Sound de verdade sempre que mudam, tanto no menu de Config quanto ao
    // carregar/iniciar um save).
    float music_volume = 0.6f;   // 0.0 - 1.0
    float sfx_volume = 0.8f;     // 0.0 - 1.0
    bool music_enabled = true;
    bool sfx_enabled = true;
    float narration_volume = 0.8f;
    bool narration_enabled = true;

    // Espelham os 4 campos de LightingSettings (lighting.h) expostos no menu - g_lighting
    // continua sendo o valor "ao vivo" que o pipeline de render le, estes aqui existem so'
    // pra persistir a escolha do jogador entre sessoes (ver config_io.cpp/reload_game_settings
    // e ui_menu.cpp, que mantem os dois em sincronia a cada mudanca no menu).
    bool lighting_enabled = true;
    bool lighting_shadows_enabled = true;
    float lighting_bloom_intensity = 0.55f;
    float lighting_vignette_intensity = 0.30f;

    int difficulty = 1;               // 0 facil, 1 normal, 2 dificil
    bool mouse_look_always = false;   // desligado: a camera so' gira com o botao do meio (pedido do jogador)
    bool camera_shake = true;
    int target_focus = 2;             // ao mirar: 0 so' aproxima, 1 vira para a criatura, 2 vira e acompanha
    bool hud_always_visible = false;
    int subtitles = 1;                // 0 desligadas, 1 normais, 2 grandes
    // 0 baixa, 1 media, 2 alta: resolucao interna da cena (render_options, main.cpp). g_render_quality e'
    // outra coisa: o alcance de visao, que o jogo ajusta sozinho pela velocidade da maquina.
    int graphics_quality = 1;
    bool fullscreen = true;
    bool vsync = true;

    // Controle. As sensibilidades multiplicam o giro padrao da camera, de 0.5 a 2.
    float pad_sensitivity = 1.0f;
    float pad_aim_sensitivity = 1.0f;
    bool pad_invert_y = false;
    float pad_vibration = 1.0f;       // 0 desliga
    float pad_dead_zone = 0.16f;      // 0 - 0.40 do curso do analogico
    int pad_glyphs = 0;               // desenho dos botoes: 0 automatico, 1 Xbox, 2 PlayStation
};

// ---- Coleta (g_collect_popups: uma linha por item, a mais nova no fim) ----
struct CollectPopup {
    Block item = Block::Air;
    int amount = 0;
    float life = 0.0f;
};

// ============= RNG =============
// Small xorshift32 PRNG used across gameplay/particle code. The seed/state (g_rng)
// stays `static` (internal) to game_state.cpp: nothing outside these two functions
// touches it directly.
uint32_t rng_next_u32();
float rng_next_f01();

// ============= Game state machine =============
enum class GameState {
    Playing = 0,
    Paused,
    Menu,
    Dead,      // Death screen
    Settings,  // Settings menu
};

// g_state is the single most-referenced global in main.cpp (menu/pause/dead/settings
// branching throughout update/render code), so it needs external linkage now that the
// enum and the variable live in this new translation unit.
extern GameState g_state;

// ============= Feedback =============
extern std::vector<CollectPopup> g_collect_popups;
extern OnboardingState g_onboarding;

void add_collect_popup(Block item, int amount);
void show_tip(const char* tecla, const char* texto, bool& shown_flag);
void update_onboarding(float dt);
void update_collect_popups(float dt);
