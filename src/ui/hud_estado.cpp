#include "hud_estado.h"

#include "ui_theme.h"

#include <algorithm>
#include <cmath>

namespace ui {

float Transicao::passo(bool ligado, float dt, float entra, float sai) {
    entrando = ligado;
    t = std::clamp(t + (ligado ? dt / entra : -dt / sai), 0.0f, 1.0f);
    return alfa();
}

float Transicao::alfa() const { return 1.0f - (1.0f - t) * (1.0f - t) * (1.0f - t); }

void Pulso::passo(bool tecla, float dt) {
    resta = std::max(0.0f, resta - dt);
    if (tecla) {
        if (!antes) {
            resta = 4.0f;
            segurado = 0.0f;
        }
        segurado += dt;
    } else if (antes && segurado >= 0.35f) {
        resta = 2.0f;
    }
    antes = tecla;
}

Reserva reserva(float v) { return v <= 10.0f ? Reserva::Critico : v <= 25.0f ? Reserva::Atencao : Reserva::Normal; }

void Sinal::passo(float valor, float dt) {
    resta = std::max(0.0f, resta - dt);
    pisca = std::max(0.0f, pisca - dt);
    const Reserva agora = reserva(valor);
    if (ref < 0.0f) {
        ref = valor;
        nivel = agora;
        return;
    }
    if (std::fabs(valor - ref) >= 5.0f) {
        ref = valor;
        resta = std::max(resta, 3.0f);
    }
    if (agora != nivel) {
        if (agora > nivel) pisca = 0.6f;
        nivel = agora;
    }
}

bool FilaAvisos::empurrar(const std::string& texto, TipoAviso tipo) {
    if (texto.empty() || (tipo != TipoAviso::Controle && recentes.count(texto))) return false;
    const Aviso novo{texto, tipo, tipo == TipoAviso::Critico ? 5.0f : 3.0f};
    if (tipo == TipoAviso::Critico) {
        // Fura a fila: passa na frente de tudo que nao e' critico.
        auto p = std::find_if(fila.begin(), fila.end(), [](const Aviso& a) { return a.tipo != TipoAviso::Critico; });
        fila.insert(p, novo);
        if ((int)fila.size() > kFila + 1) fila.pop_back();
    } else {
        if ((int)fila.size() > kFila) return false;   // um na tela + 3 esperando
        fila.push_back(novo);
    }
    recentes[texto] = kSemRepetir;
    return true;
}

void FilaAvisos::passo(float dt, bool na_tela) {
    for (auto it = recentes.begin(); it != recentes.end();) {
        it->second -= dt;
        it = it->second <= 0.0f ? recentes.erase(it) : std::next(it);
    }
    if (!na_tela || fila.empty()) return;
    fila.front().resta -= dt;
    if (fila.front().resta <= 0.0f) fila.pop_front();
}

float tempo_de_leitura(const std::string& fala) {
    const auto letras = std::count_if(fala.begin(), fala.end(), [](char c) { return (c & 0xC0) != 0x80; });
    return 1.5f + 0.06f * (float)letras;
}

bool FilaRadio::passo(float dt, bool escolha, bool gravacao) {
    if (escolha || dt <= 0.0f) return false;
    if (no_ar) {
        tempo += dt;
        no_ar = gravacao || tempo < tempo_de_leitura(atual.fala);
    }
    if (no_ar || gravacao || espera.empty()) return false;
    atual = espera.front();
    espera.pop_front();
    tempo = 0.0f;
    no_ar = true;
    return true;
}

float alfa_vida_inimigo(float desde_o_dano, float distancia) {
    if (distancia > 40.0f) return 0.0f;
    return std::clamp((kVidaInimigoSegundos - desde_o_dano) / 0.26f, 0.0f, 1.0f);
}

bool RelogioObjetivo::passo(const Objetivo& o, bool pulso, float dt) {
    // Missao abre tambem ao entrar no mundo; meta secundaria so' quando muda.
    const std::string agora = o.titulo + '|' + o.texto + '|' + o.contador;
    const bool missao = o.ativo && !o.secundario;
    if (agora != chave && (missao || !chave.empty())) resta = missao ? 9.0f : 6.0f;
    chave = agora;
    resta = std::max(0.0f, resta - dt);
    return o.ativo && (resta > 0.0f || pulso || o.com_tempo);
}

float largura_do_rastreador(float vw, bool chefe) {
    const float livre = vw * 0.3f;
    return chefe ? std::min(livre, vw / 2 - 400.0f - kMargemHud - 24.0f) : livre;
}

bool rastreador_cabe_com_chefe(float vw) { return largura_do_rastreador(vw, true) >= 360.0f; }

Lugares disputar(const Pedidos& p) {
    Lugares l{};
    l.chefe = p.chefe;
    l.ondas = p.ondas && !p.chefe;
    const bool luta = p.chefe || p.ondas;
    l.anuncio = p.anuncio && !luta && !p.combate;
    l.aviso = p.aviso && !l.anuncio;
    l.aviso_y = luta ? 76.0f : 0.0f;
    l.planeta = p.planeta && !luta && !l.anuncio && !l.aviso;
    l.escolha = p.escolha;
    l.radio = p.radio && !p.escolha;
    l.rastreador = p.rastreador && (!p.chefe || p.cabe_com_chefe);
    l.rastreador_inteiro = l.rastreador && p.rastreador_inteiro && !p.chefe;
    l.base = p.base && !p.combate;
    l.rover = p.rover;
    l.barra = p.barra && !p.rover;
    l.maos = !p.rover;
    return l;
}

}  // namespace ui
