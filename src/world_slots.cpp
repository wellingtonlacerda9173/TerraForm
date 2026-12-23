#include "world_slots.h"

#include "raylib_platform.h"
#include "math_core.h"
#include "game_state.h"
#include "world.h"
#include "player_physics.h"
#include "modules_building.h"
#include "items_particles.h"
#include "creatures.h"
#include "minimap.h"
#include "font.h"
#include "render_primitives.h"
#include "user_paths.h"
#include "config_io.h"
#include "game_clock.h"

#include <algorithm>
#include <cstdio>
#include <optional>
#include <vector>

// Globais de main.cpp, por extern local - mesmo padrao que ui_menu.cpp/minimap.cpp/sky.cpp ja
// usam pra estes mesmos simbolos (ver a nota no topo de ui_menu.cpp).
extern std::vector<Alert> g_alerts;
extern float g_day_time;
extern std::vector<ShootingStar> g_shooting_stars;
extern Vec2 g_cam_pos;
extern float g_suit_integrity;

// Definidos em main.cpp. Nao estao em nenhum header - clear_falling_meteors ja era extern-declarada
// assim em save_load.cpp, e clear_alert_cooldowns segue o mesmo padrao.
void clear_falling_meteors();
void clear_alert_cooldowns();


static std::optional<unsigned> g_fixed_world_seed;

void fix_world_seed(unsigned seed) { g_fixed_world_seed = seed; }

unsigned world_seed_now() {
    return g_fixed_world_seed.value_or((unsigned)(game_time() * 1000000.0));
}

static bool g_show_world_loading = false;

void report_world_loading(const char* message, float progress) {
    if (g_show_world_loading) draw_loading_screen(message, progress);
}

void draw_loading_screen(const char* message, float progress) {
    if (!IsWindowReady()) return;   // testes geram e carregam mundos sem janela
    int win_w = GetScreenWidth();
    int win_h = GetScreenHeight();
    BeginDrawing();
    DrawRectangleGradientV(0, 0, win_w, win_h, Color{9, 19, 34, 255}, Color{27, 21, 32, 255});
    float x = win_w * 0.12f, y = win_h * 0.68f, width = win_w * 0.76f;
    DrawRectangle((int)x, (int)(y - 95), 4, 75, Color{68, 198, 220, 255});
    DrawTextEx(GetFontDefault(), "TERRAFORMA", Vector2{x + 18, y - 96}, 32, 2, RAYWHITE);
    DrawTextEx(GetFontDefault(), message, Vector2{x + 18, y - 46}, 20, 1, Color{165, 204, 218, 255});
    DrawRectangle((int)x, (int)y, (int)width, 5, Color{38, 57, 72, 255});
    if (progress >= 0.0f) {
        DrawRectangle((int)x, (int)y, (int)(width * std::clamp(progress, 0.0f, 1.0f)), 5, Color{68, 198, 220, 255});
    }
    EndDrawing();
}

// ============================================================================
// ESTADO TRANSITORIO DE SESSAO
// ============================================================================
// Tudo que e' "coisa acontecendo agora no mundo em que eu estou" e portanto NAO pode atravessar
// pra outro mundo. Separado de start_new_world() porque o caminho de CARREGAR um slot vai precisar
// exatamente da mesma limpeza - e hoje load_game() so' faz parte dela.
//
// Cada item aqui e' uma lacuna real medida, nao precaucao: as tres copias antigas de Novo Jogo
// limpavam so' os sete primeiros vetores.
void reset_transient_session_state() {
    g_modules.clear();
    g_particles.clear();
    g_shooting_stars.clear();
    g_construction_queue.clear();
    g_alerts.clear();
    g_collect_popups.clear();
    g_drops.clear();

    // --- daqui pra baixo, o que nenhuma das copias antigas limpava ---

    // Filas de fluido: guardam coordenadas de tile do mundo antigo e sao consumidas todo frame,
    // inclusive com o menu aberto. Era o pior caso - corrupcao silenciosa de terreno no mundo novo.
    reset_fluid_state();

    // Meteoro em voo: clear_falling_meteors() so' era chamado por load_game(), nunca por Novo Jogo.
    // Um meteoro mirado no mundo antigo abre uma cratera de raio 10 no novo.
    clear_falling_meteors();

    // Cooldown de alerta: um aviso suprimido continuava suprimido no mundo novo, entao o jogador
    // podia perder a primeira ocorrencia de um aviso importante sem nenhuma razao visivel.
    clear_alert_cooldowns();

    // Criaturas, projeteis, abates, claroes de impacto e marcas de queimado.
    reset_creature_state();

    // Latch de descoberta de POI + cooldown do scanner.
    reset_poi_discovery();

    // Onboarding: as dicas de primeiro contato tem que voltar a aparecer num mundo novo.
    g_onboarding = OnboardingState();
}


// Tudo o que vem depois de g_world apontar para um mundo recem-gerado.
static void enter_fresh_world() {
    // Ordem load-bearing: spawn_player_new_game() chama reset_objectives()/reset_creature_state()/
    // reset_poi_discovery() ANTES de generate_base(), e generate_base() marca coisas como
    // construidas. Ver a nota em player_physics.cpp. Por isso o reset transitorio vem DEPOIS -
    // invertido, ele apagaria o que generate_base() acabou de montar (os slots do anel inclusive).
    spawn_player_new_game(*g_world);
    g_show_world_loading = false;

    reset_transient_session_state();

    // Estes dois nao sao tocados por spawn_player_new_game() e sobreviviam de uma partida pra
    // outra: o jogador comecava um mundo novo com o traje danificado e o jetpack no nivel em que
    // tinha morrido no mundo anterior.
    g_suit_integrity = 100.0f;
    g_player.jetpack_fuel = 100.0f;

    g_cam_pos = g_player.pos;
    g_day_time = kDayLength * 0.25f;   // comeca de manha

    g_state = GameState::Playing;
    show_tip("WASD para mover, Espaco para pular, ESC para pausar/configuracoes",
             g_onboarding.shown_first_move);
}

void start_new_world(unsigned seed) {
    delete g_world;
    // A geracao e' sincrona (World::gen() roda dentro do construtor) e o mapa e' grande, entao um
    // frame com a mensagem antes da chamada bloqueante - senao parece que o jogo travou.
    g_show_world_loading = true;
    draw_loading_screen("Alocando terreno...", 0.05f);
    g_world = new World(kWorldWidth, kWorldHeight, seed);
    draw_loading_screen("Montando a base...", 0.95f);
    enter_fresh_world();
}

void start_world_from_copy(const World& source) {
    // Aloca antes de liberar: terrain_mesh.cpp e interiors.cpp percebem a troca de mundo pelo
    // PONTEIRO, e liberar primeiro deixaria o novo nascer no mesmo endereco do antigo.
    World* fresh = new World(source);
    delete g_world;
    g_world = fresh;
    enter_fresh_world();
}

// ============================================================================
// SLOTS: CAMINHOS E MIGRACAO
// ============================================================================

static std::string slot_file(int slot, const char* suffix) {
    char name[64];
    std::snprintf(name, sizeof(name), "world%d%s", std::clamp(slot, 1, kMaxWorldSlots), suffix);
    return saves_dir() + name;
}

std::string world_slot_path(int slot)        { return slot_file(slot, ".tf3d"); }
std::string world_slot_backup_path(int slot) { return slot_file(slot, ".bak"); }
std::string world_slot_temp_path(int slot)   { return slot_file(slot, ".tmp"); }

void migrate_legacy_save() {
    std::string target = world_slot_path(1);
    if (file_exists(target)) return;   // ja existe mundo 1: nao sobrescrever nada

    // As duas posicoes onde o save podia estar antes. Era um nome relativo cru ("save_slot0.tf2d")
    // entregue a um ofstream, entao o arquivo caia no diretorio de trabalho do processo - na
    // pratica BuildAgent\ quando lancado de la, ou a pasta do exe.
    const std::string legacy[] = {
        std::string("save_slot0.tf2d"),
        exe_dir().empty() ? std::string() : (exe_dir() + "save_slot0.tf2d"),
    };
    for (const std::string& old : legacy) {
        if (old.empty() || !file_exists(old)) continue;
        // Mover em vez de copiar: sao ~22 MB, e mover deixa claro que o save antigo nao ficou
        // para tras em dois lugares divergentes.
        if (move_file_replace(old, target, false)) {
            log_line("save antigo '%s' migrado para o mundo 1 ('%s')", old.c_str(), target.c_str());
        } else {
            log_line("FALHA ao migrar save antigo '%s' (erro %lu)", old.c_str(), last_os_error());
        }
        return;
    }
}
