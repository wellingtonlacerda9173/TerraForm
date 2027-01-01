#include "action_wheel.h"

#include "dial.h"
#include "hud.h"
#include "hud_interno.h"

#include "actions.h"
#include "campaign/campaign.h"
#include "config_types.h"
#include "creatures.h"
#include "game_state.h"
#include "input.h"
#include "interiors.h"
#include "inventory_crafting.h"
#include "minimap.h"
#include "player_physics.h"
#include "rare_actions.h"
#include "rumble.h"
#include "session_state.h"
#include "vehicle/rover.h"
#include "world.h"

#include <algorithm>
#include <array>
#include <cmath>

extern MiniMapRuntime g_minimap;
extern bool g_show_build_menu, g_has_target, g_target_in_range;
extern int g_target_x, g_target_y, g_base_x, g_base_y;
extern float g_suit_integrity;

namespace ui {
namespace {

enum Setor { kReparar, kRefinar, kComponentes, kModulo, kPistola, kAlcance, kBase, kRover, kSetores };

constexpr float kAbre = 0.15f;      // segundos segurando; menos que isto é um toque
constexpr float kLembra = 2.0f;     // segundos em que reabrir já vem com a última ação marcada

struct Roda {
    bool aberta = false;
    bool vista_presa = false;
    bool voltar_antes = false;
    bool ao_volante = false;
    int setor = -1, ultimo = -1;
    float tempo = 0.0f;             // desde que o botão desceu
    float lembra = 0.0f;
    float golpe_antes = 0.0f;
};
Roda s_roda;
SESSION_STATE(s_roda);

struct Opcao {
    const char* icone;
    std::string nome, detalhe, outro_detalhe;
    std::string motivo;             // por que não dá agora; vazio = dá
    CraftCost custo{};
};

std::string porcento(float v) { return std::to_string((int)std::lround(v)) + "%"; }
bool tem_pistola() { return g_inventory[(int)Block::LaserPistol] > 0; }
int proximo_alcance() { return mostrador_lado() >= 256 ? 64 : mostrador_lado() * 2; }

Opcao reparar() {
    const bool rover = rover::driving();
    const Act act = rover ? Act::RepairRover : Act::RepairSuit;
    const float agora = rover ? rover::state().hull : g_suit_integrity;
    return {rover ? "escudo" : "traje", rover ? "Reparar o casco" : "Reparar o traje",
            "De " + porcento(agora) + " para " + porcento(std::min(100.0f, agora + 25.0f)), "", rare_refusal(act).why, rare_cost(act)};
}

Opcao aprimorar_modulo() {
    const std::string motivo = rare_refusal(Act::UpgradeModule).why;
    const std::string nome = motivo.empty() ? nome_do_modulo(g_world->get(g_target_x, g_target_y)) : "";
    return {"aprimorar", "Aprimorar módulo", nome, "", motivo, rare_cost(Act::UpgradeModule)};
}

Opcao pistola() {
    const CraftCost custo = rare_cost(Act::UpgradeWeapon);
    if (!tem_pistola()) return {"pistola", "Fabricar a pistola", "", "", can_afford(custo) ? "" : "Faltam: " + texto_falta(custo), custo};
    constexpr std::array<const char*, kWeaponMaxLevel> kNiveis{"Mk I", "Mk II", "Mk III"};
    const int nivel = weapon_level();
    const std::string salto = std::string(weapon_level_name()) + " para " + kNiveis[(size_t)std::min(nivel, kWeaponMaxLevel - 1)];
    return {"pistola", "Aprimorar a pistola", salto, "", rare_refusal(Act::UpgradeWeapon).why, custo};
}

Opcao voltar_a_base() {
    const int longe = (int)std::hypot((float)g_base_x - g_player.pos.x, (float)g_base_y - g_player.pos.y);
    const std::string metros = milhar((float)longe, 0) + " m";
    return {"voltar_base", "Voltar à base", rover::driving() ? "Você e o rover, a " + metros : "A base está a " + metros, "",
            rare_refusal(Act::Recall).why};
}

Opcao cuidar_do_rover() {
    if (rover::driving())
        return {"rover", rover::stuck() ? "Soltar o rover" : "Desvirar o rover", "Põe de pé no lugar firme mais perto", "",
                rare_refusal(Act::RightRover).why};
    const char* motivo = rover::call_refusal();
    return {"rover", "Chamar o rover", "Ele vem até a vaga", "", motivo ? motivo : ""};
}

Opcao opcao(int setor) {
    Opcao o{};
    switch (setor) {
        case kReparar: return reparar();
        case kRefinar: o = {"refinar", "Refinar liga", "5 de Liga refinada", "", rare_refusal(Act::Refine).why, rare_cost(Act::Refine)}; break;
        case kComponentes:
            o = {"componentes", "Fabricar componentes", "8 Componentes", "", rare_refusal(Act::MakeParts).why, rare_cost(Act::MakeParts)};
            break;
        case kModulo: o = aprimorar_modulo(); break;
        case kPistola: o = pistola(); break;
        case kAlcance:
            return {"bussola", "Alcance do mapa local", "Agora " + std::to_string(mostrador_lado()) + " m",
                    "Troca para " + std::to_string(proximo_alcance()) + " m", ""};
        case kBase: return voltar_a_base();
        default: return cuidar_do_rover();
    }
    if (rover::driving()) o.motivo = "Saia do rover primeiro.";
    return o;
}

void trocar_alcance() {
    const int alvo = proximo_alcance();
    while (mostrador_lado() != alvo) mostrador_zoom(alvo < mostrador_lado() ? -1 : +1);
}

void fazer(int setor) {
    switch (setor) {
        case kReparar: do_rare(rover::driving() ? Act::RepairRover : Act::RepairSuit); break;
        case kRefinar: do_rare(Act::Refine); break;
        case kComponentes: do_rare(Act::MakeParts); break;
        case kModulo: do_rare(Act::UpgradeModule); break;
        case kPistola: tem_pistola() ? do_rare(Act::UpgradeWeapon) : craft_laser_pistol(); break;
        case kAlcance: trocar_alcance(); break;
        case kBase: do_rare(Act::Recall); break;
        default: rover::driving() ? do_rare(Act::RightRover) : rover::call(); break;
    }
}

bool pode_abrir() {
    const campaign::Step* etapa = campaign::current_step();
    const bool cena = etapa && etapa->kind == campaign::StepKind::Scene;
    return g_world && uses_pad() && input_has_focus() && g_state == GameState::Playing && !g_show_build_menu &&
           !g_minimap.world_map_open && !cena && !campanha_escolhendo();
}

// O toque rápido faz o que a cápsula do módulo oferece, e ela cede a vez às outras (hud_mundo.cpp). Na Oficina há várias
// ações: lá a cápsula manda segurar.
bool capsula_do_modulo() {
    if (!g_has_target || !g_target_in_range || g_world->get(g_target_x, g_target_y) == Block::Workshop) return false;
    const Refusal nao = rare_refusal(Act::UpgradeModule);
    return is_module(g_world->get(g_target_x, g_target_y)) && !nao.settled && !campaign::prompt() && !rover::driving() &&
           !rover::prompt() && !interior_prompt();
}

void soltar() {
    Roda& r = s_roda;
    const bool toque = !r.aberta && r.tempo > 0.0f;
    const int setor = r.aberta ? r.setor : -1;
    r.aberta = false;
    r.tempo = 0.0f;
    if (toque && capsula_do_modulo()) do_rare(Act::UpgradeModule);
    if (setor < 0) return;
    if (!opcao(setor).motivo.empty()) {     // o motivo já estava escrito no centro
        rumble(Rumble::Denied);
        return;
    }
    fazer(setor);
    r.ultimo = setor;
    r.lembra = kLembra;
}

// ============= Desenho =============

constexpr float kRaio = 292.0f, kRaioIcones = 206.0f, kGrau = PI / 180.0f;

void nome_do_setor(const Opcao& o, float cx, float cy, float angulo, bool apontado, Color cor) {
    const float c = std::cos(angulo), s = std::sin(angulo);
    const float x = cx + c * (kRaio + 34), y = cy + s * (kRaio + 34), w = medir(o.nome, kTxApoio);
    const bool no_eixo = std::fabs(c) < 0.1f;
    const float esquerda = no_eixo ? x - w / 2 : c > 0 ? x + 2 : x - w - 2;
    const float meio = no_eixo ? y + (s > 0 ? 6.0f : -6.0f) : y;
    capsula(esquerda - 16, meio - 17, w + 32, 34, apontado ? 0.88f : 0.80f);
    txt(o.nome, esquerda, meio + 7, {kTxApoio, apontado ? cor : o.motivo.empty() ? kOsso : kOsso3, 0, 0, 1, false});
}

void desenhar_setor(const Opcao& o, int i, float cx, float cy, bool apontado, Color cor) {
    const float angulo = (i * 45.0f - 90.0f) * kGrau;
    const float x = cx + std::cos(angulo) * kRaioIcones, y = cy + std::sin(angulo) * kRaioIcones;
    const bool da = o.motivo.empty();
    disco(x, y, 38, kTinta, apontado ? 0.92f : 0.55f);
    anel(x, y, apontado ? 34.5f : 36.0f, 38, 0, 360, apontado ? cor : kOsso, apontado ? 1.0f : da ? 0.80f : 0.26f);
    icone(o.icone, x, y, apontado ? 40.0f : 34.0f, apontado ? cor : da ? kOsso : kOsso3, apontado || da ? 1.0f : 0.85f);
    nome_do_setor(o, cx, cy, angulo, apontado, cor);
}

void ponteiro(float cx, float cy, int setor, Color cor) {
    const float angulo = (setor * 45.0f - 90.0f) * kGrau, x = cx + std::cos(angulo) * 148, y = cy + std::sin(angulo) * 148;
    const float c = std::cos(angulo + PI / 2), s = std::sin(angulo + PI / 2);
    const auto canto = [&](float px, float py) { return Vector2{x + px * c - py * s, y + px * s + py * c}; };
    const Vector2 a = canto(0, -9), b = canto(8, 5), d = canto(-8, 5);
    tri(a.x, a.y, b.x, b.y, d.x, d.y, cor);
}

void desenhar_custo(const CraftCost& custo, float cx, float y) {
    const std::vector<Parcela> lista = parcelas(custo);
    float w = -18;
    for (const Parcela& p : lista) w += 48 + medir(std::to_string(p.quanto), kTxCorpo);
    float x = cx - w / 2;
    for (const Parcela& p : lista) {
        const Elemento* e = elemento(p.bloco);
        icone(e->icone, x + 13, y - 8, 26, e->cor);
        x += 48 + txt(std::to_string(p.quanto), x + 30, y, {kTxCorpo, kOsso, 0, 0, 1, false});
    }
}

void desenhar_centro(const Opcao& o, float cx, float cy) {
    struct Linha { std::string texto; Color cor; };
    const bool da = o.motivo.empty();
    std::vector<Linha> linhas;
    const auto juntar = [&](const std::string& s, Color cor) {
        if (!s.empty()) for (const std::string& parte : quebra(s, kTxApoio, 226)) linhas.push_back({parte, cor});
    };
    juntar(da ? o.detalhe : o.motivo, da ? kOsso : kAmbar);
    if (da) juntar(o.outro_detalhe, kOsso2);

    const std::vector<std::string> nome = quebra(o.nome, kTxItem, 220);
    const bool com_custo = da && !parcelas(o.custo).empty();
    float y = cy - (nome.size() * 34 + 6 + linhas.size() * 26 + (com_custo ? 38 : 0)) / 2.0f + 26;
    for (const std::string& parte : nome) {
        txt(parte, cx, y, {kTxItem, kOsso, 0.5f, 0, 1, false});
        y += 34;
    }
    y += 2;
    for (const Linha& l : linhas) {
        txt(l.texto, cx, y, {kTxApoio, l.cor, 0.5f, 0, 1, false});
        y += 26;
    }
    if (com_custo) desenhar_custo(o.custo, cx, y + 8);
}

}  // namespace

void roda_fechar() {
    if (s_roda.tempo > 0.0f) act_let_go(Act::Wheel);
    s_roda.aberta = false;
    s_roda.tempo = 0.0f;
}

bool roda_aberta() { return s_roda.aberta; }
// Desde o aperto: quem já inclina o analógico antes de a roda surgir está escolhendo, não olhando.
bool roda_prende_a_vista() { return s_roda.vista_presa || s_roda.tempo > 0.0f; }
int roda_setor() { return s_roda.aberta ? s_roda.setor : -1; }

void roda_atualizar(float dt) {
    Roda& r = s_roda;
    const Vec2 ponta = act_choose();
    r.lembra = std::max(0.0f, r.lembra - dt);
    r.vista_presa = r.aberta || (r.vista_presa && vec2_length(ponta) > 0.1f);
    const bool levou_golpe = g_player_hit_timer > r.golpe_antes, trocou = rover::driving() != r.ao_volante;
    r.golpe_antes = g_player_hit_timer;
    r.ao_volante = rover::driving();
    const bool cancela = act_pressed(Act::Back, r.voltar_antes);
    if (levou_golpe || trocou || !pode_abrir()) return roda_fechar();
    // Deixar de valer não é soltar: só o dedo que sai do botão faz a ação.
    if (!act_down(Act::Wheel)) return act_released(Act::Wheel) ? soltar() : roda_fechar();

    r.tempo += dt;
    if (!r.aberta) {
        if (r.tempo < kAbre) return;
        r.aberta = r.vista_presa = true;
        r.setor = r.lembra > 0.0f ? r.ultimo : -1;
    }
    if (cancela) {
        act_let_go(Act::Back);              // o mesmo botão abre a construção
        return roda_fechar();
    }
    constexpr float kAponta = 0.5f;
    if (vec2_length(ponta) > kAponta)
        r.setor = ((int)std::lround(std::atan2(ponta.x, ponta.y) / (45.0f * kGrau)) + kSetores) % kSetores;
}

void roda_desenhar() {
    if (!s_roda.aberta) return;
    constexpr float kSurge = 0.09f;
    const Camada camada(std::clamp((s_roda.tempo - kAbre) / kSurge, 0.25f, 1.0f));
    const float cx = vw() / 2, cy = vh() / 2 - 20;
    const int setor = s_roda.setor;
    const Opcao apontada = setor >= 0 ? opcao(setor) : Opcao{};
    const Color cor = setor < 0 ? kOsso : apontada.motivo.empty() ? kLume : kAmbar;

    disco(cx, cy, kRaio * 0.9f, kTinta, 0.42f);
    anel_suave(cx, cy, kRaio * 0.9f, kRaio * 2.1f, 0, 360, kTinta, 0.42f, 0.0f);
    disco(cx, cy, kRaio + 12, kTinta, 0.70f);
    anel(cx, cy, kRaio + 10.6f, kRaio + 12, 0, 360, kOsso, 0.20f);
    // Nove marcas por setor; a longa separa um do outro.
    aro(cx, cy, kRaio, 72, 9, [&](int i) { return setor >= 0 && i / 9 == setor ? Marca{cor, 1.0f} : Marca{kOsso, 0.34f}; },
        {-22.5f, 337.5f, 2.4f, 9.0f, 17.0f});
    for (int i = 0; i < kSetores; ++i) desenhar_setor(opcao(i), i, cx, cy, i == setor, cor);

    if (setor < 0) {
        txt("Ações", cx, cy - 8, {kTxItem, kOsso, 0.5f, 0, 1, false});
        txt("Incline o analógico", cx, cy + 24, {kTxApoio, kOsso2, 0.5f, 0, 1, false});
    } else {
        ponteiro(cx, cy, setor, cor);
        desenhar_centro(apontada, cx, cy);
    }
    const char* soltar = setor < 0 ? "soltar para fechar" : apontada.motivo.empty() ? "soltar para fazer" : "soltar fecha, sem gastar nada";
    capsula_de_teclas(cx, vh() - 74, {{"{olhar}", "escolher"}, {"{roda}", soltar}, {"{voltar}", "cancelar"}}, kOsso, true);
}

}  // namespace ui
