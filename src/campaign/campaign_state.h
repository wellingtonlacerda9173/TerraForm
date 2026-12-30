#pragma once

// Interno a campanha: o estado partilhado entre campaign*.cpp.

#include "campaign/campaign.h"

namespace campaign {

extern Progress g_progress;

// O que nao vai para o save: recomeca do zero ao carregar.
struct Run {
    int line = 0;                 // fala atual da cena
    float line_time = 0.0f;
    float skip = 0.0f;            // Espaco segurado
    float hold = 0.0f;            // E segurado, 0..1
    Site hold_site = Site::None;
    int option = -1;              // escolha segurada
    float option_hold = 0.0f;
    float pause = 0.0f;           // ate' a onda (ou a reposicao) nascer
    bool spawned = false;         // a onda atual ja' entrou em cena
    int misses = 0;               // tentativas seguidas de por uma criatura que nao acharam lugar
    float object_life = 1.0f;     // etapa de proteger
    float lit = 100.0f;           // segundos desde que a base acendeu
    float since_save = 0.0f;
    bool save_pending = false;
    bool saves = false;           // partida de verdade: grava sozinha
    float day_speed = 1.0f;
    float healing = 0.0f;         // fracao de vida a devolver no intervalo
    bool in_vehicle = false;
    bool release_e = false;       // acabou de interagir: o E ainda apertado nao vira tiro nem picareta
    std::optional<Prompt> prompt;
};
extern Run g_run;

const Mission& mission_at(int index);

// ---- Etapas (campaign_steps.cpp) ----
void step_entered(const Step& step);
void step_left(const Step& step);
// true = cumprida.
bool update_step(const Step& step, float dt);
bool update_interactions(float dt);        // true = a etapa atual, de interagir, terminou
bool already_done(const Step& step);
int wave_size(const Step& step, int wave);
int kills_in_wave();
const Creature* nearest_target();
bool crate_needed();

// ---- Fluxo (campaign.cpp) ----
void enter_step(bool speak);
void finish_step();
void apply(Effect effect, Site where);
void keep_out_of_props();              // o corpo do jogador nao atravessa os objetos da campanha
void say(const std::vector<Line>& lines);
void ask_checkpoint();

// ---- HUD (campaign_hud.cpp) ----
void refresh_map();
void clear_panels();
void show_scene(const Step& step);
void show_choice(const Step& step);
void show_fight(const Step& step);
void announce_mission(const Mission& mission, bool finished);
Site objective_site();                 // lugar para onde a etapa manda ir; None = nenhum

}  // namespace campaign
