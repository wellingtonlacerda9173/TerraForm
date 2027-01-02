// O que a campanha mostra: rastreador, marcador, mapa, cena, escolha e ondas.

#include "campaign/campaign_state.h"

#include "campaign/campaign_act3.h"
#include "campaign/campaign_act4.h"
#include "campaign/colony.h"
#include "creatures.h"
#include "player_physics.h"
#include "ui/hud.h"
#include "ui/map_screen.h"

#include <algorithm>
#include <cmath>

namespace campaign {

namespace {

constexpr const char* kActs[] = {"", "Ato I", "Ato II", "Ato III", "Ato IV"};

std::string minutes(float seconds) {
    const int s = (int)std::ceil(seconds);
    return std::to_string(s / 60) + (s % 60 < 10 ? ":0" : ":") + std::to_string(s % 60);
}

// No meio do ataque a base esta' a' vista: a seta para ela so' distrai.
bool near_site(Site s) { return std::hypot(site(s).x - g_player.pos.x, site(s).z - g_player.pos.y) < 60.0f; }

}  // namespace

Site objective_site() {
    const Step* step = current_step();
    if (!step) return Site::None;
    if (step->kind == StepKind::Build) return crate_needed() ? Site::Supplies : Site::None;
    if (step->by_scanner) return g_run.scan_left > 0.0f ? step->site : Site::None;
    if (step->ordered) return Site::Ruins;      // a ordem quem diz e' a parede, nao o marcador
    if (defending_beacon()) return last_beacon();
    if (step->kind != StepKind::Interact) return step->site;
    Site best = Site::None;
    float best_distance = 1e9f;
    for (int i = 0; i < step->count; ++i) {
        const Site s = (Site)((int)step->site + i);
        const float d = std::hypot(site(s).x - g_player.pos.x, site(s).z - g_player.pos.y);
        if (site_used(s) || d >= best_distance) continue;
        best = s;
        best_distance = d;
    }
    return best;
}

void announce_mission(const Mission& mission, bool finished) {
    ui::Anuncio a;
    a.sobre = finished ? "Missão concluída" : std::string(kActs[mission.act]) + "  ·  Missão " + std::to_string(g_progress.mission + 1);
    a.titulo = mission.title;
    a.fim = finished;
    if (finished) for (const Reward& reward : mission.rewards) a.premio.push_back({reward.icon, reward.text});
    else a.objetivo = mission.goal;
    ui::campanha_anuncio(a);
}

void clear_panels() {
    ui::campanha_cinema(nullptr);
    ui::campanha_final(nullptr);
    ui::campanha_escolha(nullptr);
    ui::campanha_ondas(nullptr);
    ui::campanha_chefe(nullptr);
    ui::campanha_medidor(nullptr);
    g_run.gauge = false;
}

void show_scene(const Step& step) {
    const std::string radio = ui::campanha_radio_no_ar();
    const ui::Cinema scene{radio.empty() ? step.lines[(size_t)g_run.line].text : radio, g_run.skip};
    ui::campanha_cinema(&scene);
}

void show_choice(const Step& step) {
    ui::Escolha choice;
    choice.pergunta = step.text;
    for (int i = 0; i < 2; ++i) {
        choice.opcao[i] = step.options[i].label;
        choice.detalhe[i] = step.options[i].detail;
    }
    choice.sel = g_run.option;
    choice.v = std::min(1.0f, g_run.option_hold);
    ui::campanha_escolha(&choice);
}

void show_fight(const Step& step) {
    if (step.kind == StepKind::Boss) {
        const Creature* target = nearest_target();
        if (!target) return;
        const float life = (float)target->hp / (float)std::max(1, target->max_hp);
        const ui::Chefe chief{step.action, life, life > 0.66f ? 1 : life > 0.33f ? 2 : 3};
        ui::campanha_chefe(&chief);
        return;
    }
    if (step.kind != StepKind::Defend || g_progress.wave >= (int)step.waves.size()) return;
    const int total = std::max(1, wave_size(step, g_progress.wave)), left = total - kills_in_wave();
    const ui::Ondas waves{g_progress.wave + 1, (int)step.waves.size(), left, (float)left / (float)total};
    ui::campanha_ondas(&waves);
}

// Mapa e mostrador: o objetivo primeiro (a rota vai ate' ele) e os lugares por onde a historia ja' passou.
void refresh_map() {
    std::vector<ui::LocalMapa>& places = ui::locais_do_mapa();
    places.clear();
    if (!g_progress.sites[(size_t)Site::Base].valid()) return;
    const Site target = objective_site();
    auto add = [&](Site s, bool mission) {
        const SitePos at = site(s);
        if (at.valid()) places.push_back({at.x, at.z, site_icon(s), site_name(s), mission});
    };
    if (target != Site::None) add(target, true);
    if (has(kCrashSite) && target != Site::Lander) add(Site::Lander, false);
    if ((g_progress.mission > 2 || has(kBlackBox)) && target != Site::Aurora) add(Site::Aurora, false);
    for (int i = 0; i < 3; ++i)
        if (post_lit(i)) add((Site)((int)Site::Post1 + i), false);
    if (has(kRegionRevealed)) {
        for (const Site s : {Site::Peak, Site::Vesper, Site::Fissure1, Site::Fissure2, Site::Fissure3, Site::FrozenLake, Site::Volcano})
            if (s != target) add(s, false);
    }
    if (has(kRuinsFound) && target != Site::Ruins) add(Site::Ruins, false);
    for (int i = 0; i < kBeacons; ++i)
        if (beacon_lit(i) && target != beacon_site(i)) add(beacon_site(i), false);
    if (has(kBeaconsTaken) && target != Site::Seeder) add(Site::Seeder, false);
}

}  // namespace campaign

namespace ui {

Objetivo objetivo_atual() {
    using namespace campaign;
    Objetivo o;
    if (const Step* step = current_step()) {
        if (step->kind == StepKind::Scene || step->kind == StepKind::Choose || step->kind == StepKind::Credits) return o;
        o.ativo = true;
        o.titulo = current_mission()->title;
        o.texto = step->text;
        if (step->kind == StepKind::Build && crate_needed()) o.texto = "Pegue as peças que faltam na caixa perto da eclusa";
        if (step->count > 1) {
            o.passos = step->count;
            o.feitos = std::min(progress().count, step->count);
        } else if (step->kind == StepKind::Kill) {
            const int total = wave_size(*step, 0);
            if (total > 1) {
                o.passos = total;
                o.feitos = kills_in_wave();
            }
        }
        if (o.passos > 1) o.contador = std::to_string(o.feitos) + " de " + std::to_string(o.passos);
        const float left = countdown();
        if (left >= 0.0f) {
            o.com_tempo = true;
            o.v = left / std::max(1.0f, step->sky.seconds * difficulty().time);
            o.contador += (o.contador.empty() ? "" : "  ·  ") + std::string("anoitece em ") + minutes(left);
        }
        if (step->kind == StepKind::Protect) {
            const float wait = std::max(0.0f, step->seconds - progress().timer);
            o.contador = "o gelo cede em " + minutes(wait);
            o.com_tempo = true;
            o.v = wait / std::max(1.0f, step->seconds);
        }
        if (step->kind == StepKind::Escape) o.contador = escape_counter(*step);
        const bool fight = step->kind == StepKind::Kill || step->kind == StepKind::Boss;
        if (const Creature* target = fight ? nearest_target() : nullptr) {
            o.com_alvo = true;
            o.alvo_x = target->x;
            o.alvo_z = target->z;
        } else if (const Site where = objective_site(); where != Site::None && !fight && !(step->kind == StepKind::Defend && near_site(where))) {
            o.com_alvo = true;
            o.alvo_x = site(where).x;
            o.alvo_z = site(where).z;
            o.alvo_topo = site_top(where);
        }
        return o;
    }
    const int goal = colony::current();
    if (story() || goal >= colony::kGoals) return o;
    o.ativo = o.secundario = true;
    o.titulo = colony::text(goal).title;
    o.texto = colony::text(goal).hint;
    o.contador = colony::counter(goal);
    if (const size_t slash = o.contador.find('/'); slash != std::string::npos) {
        o.feitos = std::stoi(o.contador);
        o.passos = std::stoi(o.contador.substr(slash + 1));
        o.contador.replace(slash, 1, " de ");
    }
    return o;
}

}  // namespace ui
