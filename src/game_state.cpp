#include "game_state.h"
#include "ui/hud.h"

#include "session_state.h"

// ============= RNG =============
// Extracted verbatim from main.cpp (original lines ~1550-1561).
static uint32_t g_rng = 0xA341316Cu;

uint32_t rng_next_u32() {
    g_rng ^= g_rng << 13;
    g_rng ^= g_rng >> 17;
    g_rng ^= g_rng << 5;
    return g_rng;
}

float rng_next_f01() {
    return (rng_next_u32() & 0x00FFFFFFu) / (float)0x01000000u;
}

// ============= Game state machine =============
GameState g_state = GameState::Playing;

// ============= Toast / feedback globals =============
std::vector<CollectPopup> g_collect_popups;
OnboardingState g_onboarding;

SESSION_STATE(g_rng);
SESSION_STATE(g_state);
SESSION_STATE(g_collect_popups);
SESSION_STATE(g_onboarding);

void set_toast(const std::string& msg, float) { ui::avisar_legado(msg); }
void show_error(const std::string& msg) { ui::avisar_legado(msg); }
void add_alert(const std::string& msg, float, float, float, float, float) { ui::avisar_legado(msg); }
void bounce_hotbar_slot(int) {}

// Repetido soma e reinicia os 2 s, voltando para baixo.
void add_collect_popup(Block item, int amount) {
    for (auto it = g_collect_popups.begin(); it != g_collect_popups.end(); ++it) {
        if (it->item != item) continue;
        amount += it->amount;
        g_collect_popups.erase(it);
        break;
    }
    g_collect_popups.push_back({item, amount, 2.0f});
    if (g_collect_popups.size() > 4) g_collect_popups.erase(g_collect_popups.begin());
}

void update_collect_popups(float dt) {
    for (auto it = g_collect_popups.begin(); it != g_collect_popups.end();) {
        it->life -= dt;
        it = it->life <= 0.0f ? g_collect_popups.erase(it) : it + 1;
    }
}

// ============= FUNCOES DE ONBOARDING =============

// Dica de primeiro contato: uma vez por mundo, 5 s ou ate' a acao ser feita.
void show_tip(const char* tecla, const char* texto, bool& shown_flag) {
    if (shown_flag) return;
    shown_flag = true;
    g_onboarding.tecla = tecla;
    g_onboarding.current_tip = texto;
    g_onboarding.tip_timer = 5.0f;
}

// Atualizar sistema de onboarding
void update_onboarding(float dt) {
    if (g_onboarding.tip_timer > 0.0f) {
        g_onboarding.tip_timer -= dt;
        if (g_onboarding.tip_timer <= 0.0f) {
            g_onboarding.current_tip = "";
        }
    }
}
