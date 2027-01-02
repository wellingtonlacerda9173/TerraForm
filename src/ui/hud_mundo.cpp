// Presos ao mundo: marcador, seta de borda, obra, interacao e dica de primeiro contato.

#include "hud_interno.h"

#include "action_text.h"
#include "building_interaction.h"
#include "campaign/campaign.h"
#include "camera.h"
#include "config_types.h"
#include "game_state.h"
#include "interiors.h"
#include "inventory_crafting.h"
#include "modules_building.h"
#include "player_physics.h"
#include "terrain_surface.h"
#include "vehicle/rover.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern MiniMapRuntime g_minimap;
extern bool g_has_target, g_target_in_range;
extern int g_target_x, g_target_y;

namespace ui {
namespace {

float chao(int x, int z) { return g_world->in_bounds(x, z) ? terrain_support_y(*g_world, (float)x, (float)z) : 0.0f; }

void marcador(float x, float y, int dist, Color c, bool secundario) {
    const std::string s = std::to_string(dist) + " m";
    const float w = medir(s, kTxApoio) + 24;
    // Nao tapa a mira: some quase todo quando ela esta' em cima.
    const float a = std::hypot(x - g_q.mira_x, y - g_q.mira_y) < 60 ? 0.4f : 1.0f;
    losango(x, y, 17, kTinta, 0.60f * a);
    losango(x, y, 13, c, a, 2.4f);
    if (!secundario) losango(x, y, 5.6f, c, a);
    capsula(x - w / 2, y + 24, w, 28, 0.72f * a);
    txt(s, x, y + 45, {kTxApoio, kOsso, 0.5f, 0, a, false});
}

// Alvo fora da tela ou atras: seta presa a' margem de 72 px, apontando para ele.
void seta_borda(float alvo_x, float alvo_z, int dist, Color c) {
    const float yaw = g_camera.yaw * (kPi / 180.0f);
    const float dx = alvo_x - g_player.pos.x, dz = alvo_z - g_player.pos.y;
    const float frente = dx * -std::sin(yaw) + dz * -std::cos(yaw);
    const float lado = dx * std::cos(yaw) - dz * std::sin(yaw);
    const float ang = std::atan2(lado, frente);
    const float dirx = std::sin(ang), diry = -std::cos(ang);
    const float cx = vw() / 2, cy = vh() / 2;
    const float k = std::min((cx - 72) / std::max(1e-4f, std::fabs(dirx)), (cy - 72) / std::max(1e-4f, std::fabs(diry)));
    float x = cx + dirx * k;
    float y = cy + diry * k;
    if (y > vh() - 330 && x < 370) x = 370;   // nao cai sobre o mostrador
    if (y < 140 && x < 720) y = 140;          // nem sob o painel do objetivo

    const std::string s = std::to_string(dist) + " m";
    const float w = medir(s, kTxApoio) + 24;
    disco(x, y, 20, kTinta, 0.72f);
    rlPushMatrix();
    rlTranslatef(x, y, 0);
    rlRotatef(ang * RAD2DEG, 0, 0, 1);
    tri(0, -13, 9.5f, 6.5f, -9.5f, 6.5f, c);
    rlPopMatrix();
    const int encostado = x < 110 ? 1 : x > vw() - 110 ? -1 : 0;
    const float tx = x + encostado * (w / 2 + 26), ty = y + (encostado ? 0.0f : y < cy ? 40.0f : -40.0f);
    capsula(tx - w / 2, ty - 14, w, 28);
    txt(s, tx, ty + 7, {kTxApoio, kOsso, 0.5f, 0, 1, false});
}

// Devolve false se o alvo nao esta' na tela.
bool marcar_alvo(float alvo_x, float alvo_z, float topo, Color c, bool secundario, bool com_seta) {
    const float dx = alvo_x - g_player.pos.x, dz = alvo_z - g_player.pos.y;
    const float dist = std::sqrt(dx * dx + dz * dz);
    if (dist < 4) return true;
    // Sobre um objeto, a plaqueta da distancia termina onde ele comeca. O muito alto, visto de perto, levaria o
    // marcador para fora da tela: ai' ele para na altura que o olhar ainda alcanca.
    constexpr float kPlaqueta = 58.0f;
    const float altura = topo > 0.0f ? std::min(topo, 2.0f + 0.3f * dist) : 2.0f;
    float x = 0, y = 0;
    const bool na_frente = projetar({alvo_x, chao((int)alvo_x, (int)alvo_z) + altura, alvo_z}, x, y);
    if (topo > 0.0f) y -= kPlaqueta;
    const bool visivel = na_frente && x >= 40 && y >= 40 && x <= vw() - 40 && y <= vh() - 60;
    if (visivel) marcador(x, y, (int)dist, c, secundario);
    else if (com_seta) seta_borda(alvo_x, alvo_z, (int)dist, c);
    return visivel;
}

}  // namespace

void capsula_de_teclas(float x, float y, const std::vector<Tecla>& itens, Color cor, bool centrar) {
    const float botao = dicas_de_controle() ? 34.0f : 26.0f;
    const auto largura = [&](const std::string& t) { return t.empty() ? 0.0f : std::max(32.0f, largura_tecla(t, botao)); };
    float total = 0;
    for (const Tecla& i : itens) {
        total += (i.tecla.empty() ? 0 : largura(i.tecla) + 14) + medir(i.texto, kTxApoio) + 24;
    }
    total -= 6;
    float esquerda = centrar ? x - total / 2 : x - largura(itens[0].tecla) / 2 - 2;
    esquerda = std::clamp(esquerda, 12.0f, vw() - total - 12);
    capsula(esquerda, y - 18, total, 36, 0.72f);
    float cursor = esquerda + 2;
    for (const Tecla& i : itens) {
        const float w = largura(i.tecla);
        tecla(i.tecla, cursor + w / 2, y, kOsso, botao);
        cursor += w + 14;
        cursor += txt(i.texto, cursor, y + 7, {kTxApoio, cor, 0, 0, 1, false}) + 24;
    }
}

namespace {

// "Andar   {pular} Pular": depois de tres espacos, um botao abre outro par na mesma linha.
std::vector<Tecla> pares_da_dica(const std::string& primeira, const std::string& marcado) {
    const std::string texto = traduzir(marcado);
    std::vector<Tecla> pares{{primeira, ""}};
    for (size_t i = 0; i < texto.size();) {
        size_t fim = i + 3;
        while (texto.compare(i, 3, "   ") == 0 && botao_da_letra(texto, fim)) fim += kLetraBotao;
        if (fim > i + 3) {
            pares.push_back({texto.substr(i + 3, fim - i - 3), ""});
            i = fim + 1;
        } else {
            pares.back().texto += texto[i++];
        }
    }
    return pares;
}

}  // namespace

void desenhar_marcadores(const Objetivo& o) {
    const MapWaypoint* ultimo = nullptr;
    for (int i = (int)g_minimap.waypoints.size() - 1; i >= 0 && !ultimo; --i) {
        if (g_minimap.waypoints[i].visible) ultimo = &g_minimap.waypoints[i];
    }
    // Uma so' seta de borda: a missao; sem ela, o ultimo marcador.
    const bool missao = o.ativo && o.com_alvo;
    if (missao) marcar_alvo(o.alvo_x, o.alvo_z, o.alvo_topo, kLume, o.secundario, true);
    if (ultimo) marcar_alvo((float)ultimo->x + 0.5f, (float)ultimo->y + 0.5f, 0.0f, kAmbar, true, !missao);
}

void desenhar_obras() {
    struct Obra { float x, y, d2; const ConstructionJob* job; };
    std::vector<Obra> obras;
    for (const ConstructionJob& j : g_construction_queue) {
        if (!j.active || j.slot_index < 0 || j.slot_index >= (int)g_build_slots.size()) continue;
        const BuildSlotInfo& s = g_build_slots[j.slot_index];
        const float wx = tile_center(s.x), wz = tile_center(s.y);
        float x = 0, y = 0;
        if (!projetar({wx, chao(s.x, s.y) + 2.5f, wz}, x, y) || x < 40 || y < 120 || x > vw() - 40 || y > vh() - 40) continue;
        const float dx = wx - g_player.pos.x, dz = wz - g_player.pos.y;
        obras.push_back({x, y, dx * dx + dz * dz, &j});
    }
    std::sort(obras.begin(), obras.end(), [](const Obra& a, const Obra& b) { return a.d2 > b.d2; });
    for (size_t i = 0; i < obras.size(); ++i) {
        const Obra& o = obras[i];
        const float v = o.job->total_time > 0 ? 1 - o.job->time_remaining / o.job->total_time : 1;
        const float y = o.y - 64;
        const bool com_texto = obras.size() < 3 || i + 1 == obras.size();
        if (com_texto) {
            Placa p;
            p.rotulo = "EM OBRA";
            p.texto = std::string(nome_do_modulo(o.job->module_type)) + ", " +
                      std::to_string((int)std::ceil(o.job->time_remaining)) + " s";
            p.centro = true;
            p.instr.nivel = v;
            placa(o.x, y, icone_do_modulo(o.job->module_type), p);
        } else {
            Instr in;
            in.nivel = v;
            instrumento(o.x, y, 30, icone_do_modulo(o.job->module_type), in);
        }
        linha(o.x, y + 34, o.x, y + 62, 2, kOsso, 0.8f);
        disco(o.x, y + 64, 3.4f, kOsso);
    }
}

void desenhar_interacao() {
    if (!g_world) return;
    float x = 0, y = 0;
    if (const campaign::Prompt* p = campaign::prompt()) {
        if (!projetar({p->x, chao((int)p->x, (int)p->z) + 1.7f, p->z}, x, y)) return;
        x = std::clamp(x, 220.0f, vw() - 220.0f);
        y = std::clamp(y, 160.0f, vh() - 260.0f);
        if (p->progress > 0.0f) {
            Instr segurando;
            segurando.nivel = p->progress;
            segurando.cor = kLume;
            instrumento(x, y - 58, 30, "interagir", segurando);
        }
        const bool segurar = std::string(p->key) == "{interagir}" && p->progress <= 0.0f;
        capsula_de_teclas(x, y, {{p->key, std::string(segurar ? "Segure: " : "") + p->action}}, kOsso, true);
        return;
    }
    if (rover::driving()) return;
    // Rover tem prioridade sobre porta, e porta sobre modulo.
    if (const char* acao = rover::prompt()) {
        if (!projetar({g_player.pos.x, g_player.pos_y + 1.6f, g_player.pos.y}, x, y)) return;
        capsula_de_teclas(x + 40, y - 30, {{"{entrar}", acao}}, kOsso, false);
        return;
    }
    if (const char* porta = interior_prompt()) {
        if (!projetar({g_player.pos.x, g_player.pos_y + 1.6f, g_player.pos.y}, x, y)) return;
        const std::string aviso = porta, tecla = "{entrar} ";
        const bool aberta = aviso.rfind(tecla, 0) == 0;
        capsula_de_teclas(x + 40, y - 30, {{aberta ? "{entrar}" : "", aberta ? aviso.substr(tecla.size()) : aviso}}, kOsso, false);
        return;
    }
    if (!g_has_target || !g_target_in_range || !g_world->in_bounds(g_target_x, g_target_y)) return;
    const Block b = g_world->get(g_target_x, g_target_y);
    if (!is_module(b) || pad_aim().ghost) return;       // colocando um bloco, a capsula dele e' que fala
    if (!projetar({tile_center(g_target_x), chao(g_target_x, g_target_y) + 2.0f, tile_center(g_target_y)}, x, y)) return;
    // Na Oficina ha' varias acoes: com controle, uma capsula so' leva 'a roda.
    if (b == Block::Workshop && dicas_de_controle()) {
        capsula_de_teclas(x, y, {{"{roda}", "Segure: ações da Oficina"}}, kOsso, true);
        return;
    }
    for (const Module& m : g_modules) {
        if (m.x != g_target_x || m.y != g_target_y) continue;
        const CraftCost custo = get_module_upgrade_cost(b);
        const bool pode = m.upgraded || can_afford(custo);
        if (m.upgraded) capsula_de_teclas(x, y, {{"", "Aprimorado"}}, kOsso, true);
        else capsula_de_teclas(x, y, {{"{aprimorar}", pode ? "Aprimorar: " + texto_custo(custo) : "Faltam " + texto_falta(custo)}},
                               pode ? kOsso : kAmbar, true);
        if (b == Block::Workshop) {
            capsula_de_teclas(x, y + 42, {{"{refinar}", "Refinar"}, {"{componentes}", "Componentes"}, {"{pistola}", "Aprimorar arma"}},
                              kOsso, true);
        }
        return;
    }
}

void desenhar_dica() {
    const OnboardingState& o = g_onboarding;
    if (o.tip_timer <= 0 || o.current_tip.empty()) return;
    Camada camada(std::min(1.0f, o.tip_timer / 0.26f));
    capsula_de_teclas(vw() / 2, vh() - 180, pares_da_dica(o.tecla, o.current_tip), kOsso, true);
}

}  // namespace ui
