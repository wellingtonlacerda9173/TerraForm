#include "campaign/death.h"

#include "campaign/campaign.h"
#include "game_state.h"
#include "player_physics.h"
#include "session_state.h"

namespace {
DeathCause g_cause = DeathCause::Creature;
std::string g_killer;
SESSION_STATE(g_cause);
SESSION_STATE(g_killer);
}  // namespace

void player_died(DeathCause cause, const char* killer) {
    if (g_state == GameState::Dead) return;
    g_cause = cause;
    g_killer = killer ? killer : "criatura";
    g_player.hp = 0;
    g_player.vel = {};
    g_state = GameState::Dead;
    campaign::on_player_died();
}

std::string death_text(int meters_from_base) {
    const std::string away = " a " + std::to_string(meters_from_base) + " m da base.";
    switch (g_cause) {
        case DeathCause::Oxygen:   return "O oxigênio acabou" + away;
        case DeathCause::Thirst:   return "A sede venceu" + away;
        case DeathCause::Creature: return (g_killer.rfind("O ", 0) == 0 ? "" : "Um ") + g_killer + " te derrubou.";
        case DeathCause::Lava:     return "A lava te alcançou.";
        case DeathCause::Fall:     return "A queda foi grande demais.";
        case DeathCause::Base:     return "A base desabou.";
        case DeathCause::Heat:     return "O calor do vulcão venceu o traje.";
        case DeathCause::Blast:    return "Você ficou perto demais da explosão.";
        case DeathCause::Bomb:     return "Uma pedra do vulcão te atingiu.";
    }
    return {};
}
