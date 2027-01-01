// O quadro da HUD: atualiza a visibilidade a partir do jogo e desenha na ordem certa.

#include "hud_interno.h"

#include "action_wheel.h"
#include "actions.h"
#include "audio.h"
#include "building_interaction.h"       // pad_aim
#include "config_types.h"
#include "creatures.h"
#include "dial.h"
#include "game_clock.h"
#include "game_state.h"
#include "modules_building.h"
#include "player_physics.h"
#include "session_state.h"
#include "ui_hud.h"

#include <cmath>

extern GameSettings g_settings;
extern bool g_show_build_menu;
extern int g_mouse_x, g_mouse_y;
extern bool g_mouse_left_clicked;
extern float g_player_water, g_player_food, g_suit_integrity;
extern float g_base_energy, g_base_water, g_base_oxygen, g_base_food, g_base_integrity;
extern TerraPhase g_phase;

namespace ui {

HudEstado g_hud;
SESSION_STATE(g_hud);
Quadro g_q;

void hud_reiniciar() { g_hud = HudEstado{}; }

namespace {

bool resta(float& tempo, float dt) {
    tempo = std::max(0.0f, tempo - dt);
    return tempo > 0;
}

void atualizar_sinais(float dt, bool golpe, bool tudo) {
    const float valor[kVitais] = {(float)g_player.hp, g_suit_integrity, g_player_water, g_player_food,
                                  g_player.jetpack_fuel};
    for (int k = 0; k < kVitais; ++k) g_hud.sinal[k].passo(valor[k], dt);
    if (g_hud.hp_antes >= 0 && g_player.hp < g_hud.hp_antes) g_hud.sinal[Vida].dano();
    g_hud.hp_antes = g_player.hp;
    if (golpe) {
        g_hud.sinal[Vida].dano();
        g_hud.sinal[Traje].dano();
    }
    // Jato: enquanto usa e ate' encher.
    Sinal& jato = g_hud.sinal[Jato];
    if (g_player.jetpack_active || (jato.resta > 0 && g_player.jetpack_fuel < 99.5f)) jato.resta = std::max(jato.resta, 0.2f);
    for (int k = 0; k < kVitais; ++k) g_hud.t_sinal[k].passo(tudo || g_hud.sinal[k].visivel(valor[k]), dt);
}

void atualizar_golpes(float dt, bool golpe) {
    for (Golpe& g : g_hud.golpes) g.resta = std::max(0.0f, g.resta - dt);
    if (!golpe) return;
    // Mesma direcao (20 graus) reinicia; senao ocupa a cunha mais velha.
    Golpe* vaga = &g_hud.golpes[0];
    for (Golpe& g : g_hud.golpes) {
        if (g.resta > 0 && g.dir_x * g_player_hit_dir_x + g.dir_z * g_player_hit_dir_z > std::cos(20 * DEG2RAD)) {
            vaga = &g;
            break;
        }
        if (g.resta < vaga->resta) vaga = &g;
    }
    *vaga = {g_player_hit_dir_x, g_player_hit_dir_z, 0.9f};
}

void atualizar_dicas(bool tudo) {
    OnboardingState& o = g_onboarding;
    if (o.tip_timer <= 0) {
        if (o.shown_first_move && !o.shown_pulse) show_tip("{pulso}", "Olhar o pulso", o.shown_pulse);
        return;
    }
    // A acao pedida foi feita, em qualquer aparelho: a dica sai.
    const bool feita = (o.tecla == "{andar}" && g_player.is_moving && o.tip_timer < 3.5f) || (o.tecla == "{pulso}" && tudo) ||
                       (o.tecla == "{construir}" && g_show_build_menu) ||
                       (o.tecla == "{base}" && (act_down(Act::Recall) || act_down(Act::Wheel))) ||
                       (o.tecla == "{usar}" && g_player.is_mining && o.tip_timer < 4.0f);
    if (feita) o.tip_timer = std::min(o.tip_timer, 0.26f);
}

void atualizar(float dt, const Objetivo& objetivo) {
    g_hud.pulso.passo(act_down(Act::Pulse), dt);
    if (g_settings.hud_always_visible) g_hud.pulso.resta = std::max(g_hud.pulso.resta, 1.0f);
    const bool tudo = g_hud.pulso.ativo();

    const bool golpe = g_player_hit_timer > g_hud.golpe_timer_antes + 1e-4f;
    g_hud.golpe_timer_antes = g_player_hit_timer;
    atualizar_sinais(dt, golpe, tudo);
    atualizar_golpes(dt, golpe);

    g_hud.sem_combate += dt;
    for (const Creature& c : g_creatures) {
        if (c.state == Creature::State::Chasing) g_hud.sem_combate = 0;
    }
    const bool combate = g_hud.sem_combate < 4.0f;

    // Missao aparece tambem ao entrar no mundo; meta secundaria so' quando muda.
    const std::string chave = objetivo.titulo + '|' + objetivo.texto + '|' + objetivo.contador;
    const bool missao = objetivo.ativo && !objetivo.secundario;
    if (chave != g_hud.chave_objetivo && (missao || !g_hud.chave_objetivo.empty())) g_hud.rastreador_resta = missao ? 9.0f : 6.0f;
    g_hud.chave_objetivo = chave;

    if (g_hud.fase >= 0 && g_hud.fase != (int)g_phase) g_hud.planeta_resta = 5;
    g_hud.fase = (int)g_phase;

    const float reservas[5] = {g_base_energy / 5, g_base_water / 2, g_base_oxygen / 2, g_base_food / 2, g_base_integrity};
    for (int i = 0; i < 5; ++i) {
        if (g_hud.base_antes[i] >= 0 && reserva(reservas[i]) > reserva(g_hud.base_antes[i])) g_hud.base_resta = 6;
        g_hud.base_antes[i] = reservas[i];
    }

    if (g_hud.item >= 0 && g_hud.item != (int)g_selected) g_hud.nome_resta = 2;
    g_hud.item = (int)g_selected;

    // Radio: fila sem cortar; a escolha pausa e o radio retoma.
    if (g_hud.radios.size() && g_hud.radio_tempo <= 0 && !g_hud.escolha) {
        g_hud.radio_visto = g_hud.radios.front();
    }
    if (g_hud.cinema) audio_speech(0.5f, false);
    bool falando = false;
    if (g_hud.radios.size() && !g_hud.escolha) {
        int letras = 0;
        for (char c : g_hud.radio_visto.fala) letras += (c & 0xC0) != 0x80;
        const float dura = 1.5f + 0.06f * letras;
        if (g_hud.radio_tempo <= 0) audio_speech(dura, true);
        g_hud.radio_tempo += dt;
        falando = g_hud.radio_tempo < dura;
        if (!falando) {
            g_hud.radios.pop_front();
            g_hud.radio_tempo = 0;
        }
    }

    if (g_hud.anuncio_tempo <= 0 && g_hud.anuncios.size() && !combate) {
        g_hud.anuncio_visto = g_hud.anuncios.front();
        g_hud.anuncio_tempo = g_hud.anuncio_visto.fim ? 5.0f : 4.0f;
        g_hud.anuncios.pop_front();
        play_ui_sound(g_hud.anuncio_visto.fim ? UiSound::MissionDone : UiSound::MissionNew);
        if (g_hud.anuncio_visto.fim) play_music_cue(MusicCue::MissionDone);
    }

    Pedidos p;
    p.chefe = g_hud.chefe.has_value();
    p.ondas = g_hud.ondas.has_value() || g_hud.medidor.has_value();     // o mesmo lugar da tela
    p.anuncio = g_hud.anuncio_tempo > 0;
    p.aviso = g_hud.avisos.atual() != nullptr;
    p.planeta = resta(g_hud.planeta_resta, dt) || tudo;
    p.escolha = g_hud.escolha.has_value();
    p.radio = falando;
    p.rastreador = resta(g_hud.rastreador_resta, dt) || tudo || (objetivo.ativo && objetivo.com_tempo);
    p.base = resta(g_hud.base_resta, dt) || tudo || player_in_base_complex();
    p.combate = combate;
    p.rover = g_hud.rover.has_value();
    if (pad_aim().ghost) hud_usou_barra();      // escolhendo onde por, a barra fica aberta
    p.barra = resta(g_hud.barra_resta, dt);
    g_hud.lugares = disputar(p);
    const Lugares& l = g_hud.lugares;

    if (l.anuncio) resta(g_hud.anuncio_tempo, dt);
    if (l.aviso) g_hud.aviso_visto = *g_hud.avisos.atual();
    g_hud.avisos.passo(dt, l.aviso);

    g_hud.t_aviso.passo(l.aviso, dt);
    g_hud.t_anuncio.passo(l.anuncio, dt, 0.42f, 0.6f);
    g_hud.t_radio.passo(l.radio, dt, 0.22f, 0.3f);
    g_hud.t_rastreador.passo(l.rastreador, dt);
    g_hud.t_planeta.passo(l.planeta, dt);
    g_hud.t_base.passo(l.base, dt);
    g_hud.t_nome.passo(resta(g_hud.nome_resta, dt) || tudo, dt);
    g_hud.t_barra.passo(l.barra, dt, 0.16f, 0.22f);

    atualizar_dicas(tudo);
}

// Acima de 2,4:1 a HUD fica numa area central.
void comecar_hud(int largura, int altura) {
    comecar(largura, altura, g_settings.ui_scale);
    g_q.margem = limitar_largura(vh() * 2.4f);
}

}  // namespace

void hud_desenhar(int largura, int altura) {
    const Objetivo objetivo = objetivo_atual();

    g_q.largura = largura;
    g_q.altura = altura;
    g_q.dt = g_state == GameState::Playing ? game_frame_time() : 0.0f;
    comecar_hud(largura, altura);
    const bool cursor = !uses_pad();
    g_q.mx = cursor ? g_mouse_x / escala() - g_q.margem : -1000.0f;
    g_q.my = cursor ? g_mouse_y / escala() : -1000.0f;
    g_q.mira_x = cursor ? g_q.mx : vw() / 2;
    g_q.mira_y = cursor ? g_q.my : vh() / 2;
    g_q.clique = g_mouse_left_clicked && g_state == GameState::Playing;
    const bool clicou = g_q.clique;
    atualizar(g_q.dt, objetivo);

    if (g_hud.cinema || g_hud.final) {
        g_hud_pointer_over_button = g_hud_pointer_over_elements = false;
        if (g_hud.final) desenhar_final();
        else desenhar_cinema();
        terminar();
        return;
    }

    desenhar_dano();
    desenhar_vida_inimigos();
    desenhar_numeros_de_dano();
    desenhar_marcadores(objetivo);
    desenhar_obras();
    if (!roda_aberta()) desenhar_interacao();
    desenhar_radio();      // a faixa vem antes dos instrumentos
    desenhar_escolha();
    mostrador_draw();
    desenhar_satelites();
    desenhar_rastreador(objetivo);
    desenhar_planeta();
    desenhar_base();
    desenhar_ondas();
    desenhar_medidor();
    desenhar_chefe();
    desenhar_anuncio();
    desenhar_aviso();
    if (!roda_aberta()) desenhar_dica();
    desenhar_coleta();
    if (!roda_aberta()) desenhar_barra();
    if (g_hud.lugares.maos) desenhar_maos();
    desenhar_rover();
    if (!roda_aberta()) desenhar_mira();
    roda_desenhar();
    terminar();

    if (clicou && !g_q.clique) g_mouse_left_clicked = false;
}

void hud_dica_sobre_menu(int largura, int altura) {
    if (!g_show_build_menu || g_onboarding.tecla != "{confirmar}") return;
    g_q.largura = largura;
    g_q.altura = altura;
    comecar_hud(largura, altura);
    desenhar_dica();
    terminar();
}

}  // namespace ui
