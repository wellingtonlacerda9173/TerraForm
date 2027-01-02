// Mira, vida de inimigo, numero de dano e cunha de onde veio o golpe.

#include "hud_interno.h"

#include "actions.h"
#include "building_interaction.h"       // pad_aim
#include "camera.h"
#include "creatures.h"
#include "inventory_crafting.h"
#include "player_physics.h"
#include "target_focus.h"
#include "terrain_surface.h"
#include "vehicle/rover.h"
#include "world.h"

#include <algorithm>
#include <cctype>
#include <cmath>

extern int g_place_x, g_place_y;
extern float g_mine_progress;

namespace ui {
namespace {

// So' o que se procura tem nome; solo comum, nunca.
void nome_do_alvo(Block b, float x, float y) {
    const bool modulo = is_module(b);
    const std::string nome = modulo ? nome_do_modulo(b) : nome_do_elemento(b);
    if (nome.empty()) return;
    const float w = medir(nome, kTxApoio);
    capsula(x - w / 2 - 30, y - 17, w + 48, 34);
    icone(modulo ? icone_do_modulo(b) : elemento(b)->icone, x - w / 2 - 12, y, 24, cor_do_elemento(b));
    txt(nome, x - w / 2 + 6, y + 7, {kTxApoio, kOsso, 0, 0, 1, false});
}

// Ao lado do bloco que vai ser colocado: o que o gatilho faz ou por que nao cabe.
void legenda_do_bloco(const std::string& motivo) {
    const float yaw = g_camera.yaw * (kPi / 180.0f);
    float x = 0, y = 0;
    if (!projetar({tile_center(g_place_x) + std::cos(yaw) * 0.72f, terrain_support_y(*g_world, tile_center(g_place_x), tile_center(g_place_y)) + 0.55f,
                   tile_center(g_place_y) - std::sin(yaw) * 0.72f}, x, y)) return;
    if (motivo.empty()) {
        std::string nome = nome_do_elemento(g_selected);
        if (!nome.empty()) nome[0] = (char)std::tolower((unsigned char)nome[0]);
        capsula_de_teclas(x + 34, y, {{"{usar}", "Colocar " + nome}}, kOsso, false);
        return;
    }
    capsula(x + 14, y - 18, medir(motivo, kTxApoio) + 58, 36, 0.78f);
    icone("alerta", x + 36, y, 24, kAmbar);
    txt(motivo, x + 56, y + 7, {kTxApoio, kAmbar, 0, 0, 1, false});
}

// Ferramenta na mao, no controle: o ponto no centro, o progresso em volta dele e o nome do que vale a pena.
void desenhar_ferramenta(float x, float y) {
    const PadAim& alvo = pad_aim();
    disco(x, y, 4.6f, kTinta, 0.55f);
    disco(x, y, 2.6f, kOsso);
    if (alvo.ghost) {
        legenda_do_bloco(alvo.refusal);
        return;
    }
    if (!alvo.ring) return;
    if (g_mine_progress > 0.0f) {
        anel(x, y, 17, 31, 0, 360, kTinta, 0.34f);
        aro(x, y, 24, 24, 6, aceso(g_mine_progress, 24, kLume, 1.0f, 0.34f), {0, 360, 3, 8, 11});
    }
    if (alvo.prize != Block::Air) nome_do_alvo(alvo.prize, x, y + 84);
}

}  // namespace

// Quatro arcos em volta de quem esta' em foco. Com a mira no ponto fraco eles fecham e acendem.
void desenhar_foco() {
    const std::optional<FocusMark> foco = target_focus_mark();
    float x = 0, y = 0;
    if (!foco || !projetar(foco->at, x, y)) return;
    const float longe = std::max(vec3_length(vec3_sub(foco->at, g_camera.position)), 0.1f);
    const float metro = vh() / 2 / (longe * std::tan(camera_fov() * kPi / 360.0f));
    const float r = std::clamp(foco->radius * metro, 42.0f, 0.34f * vh()) * (foco->weak ? 0.86f : 1.0f);
    const float meio = foco->weak ? 24.0f : 13.0f, grosso = foco->weak ? 3.6f : 2.6f;
    for (int i = 0; i < 4; ++i) {
        const float a = 45.0f + 90.0f * i;
        anel(x, y, r - 2.0f, r + grosso + 2.0f, a - meio - 1.0f, a + meio + 1.0f, kTinta, 0.42f);
        anel(x, y, r, r + grosso, a - meio, a + meio, foco->weak ? kLume : kOsso, foco->weak ? 1.0f : 0.85f);
    }
}

void desenhar_mira() {
    const float x = g_q.mira_x, y = g_q.mira_y;
    const bool pistola = g_selected == Block::LaserPistol;
    if (!pistola && uses_pad()) {
        if (!rover::driving()) desenhar_ferramenta(x, y);
        return;
    }
    // Fora da pistola fica so' o ponto, para mirar a mineracao.
    disco(x, y, 3.2f, kTinta, 0.6f);
    disco(x, y, 2, kOsso);
    if (!pistola) return;
    const float calor = laser_cooldown_fraction();
    const float abre = calor > 0.7f ? 3.0f : 0.0f;
    for (int i = 0; i < 4; ++i) {
        const float a = i * 90 * DEG2RAD, c = std::cos(a), s = std::sin(a), r0 = 9 + abre, r1 = 18 + abre;
        linha(x + c * r0, y + s * r0, x + c * r1, y + s * r1, 4.4f, kTinta, 0.5f);
        linha(x + c * r0, y + s * r0, x + c * r1, y + s * r1, 2.2f, kOsso);
    }
    if (calor > 0.01f) {
        const Color k = calor >= 0.999f ? kSinal : calor >= 0.75f ? kAmbar : kOsso;
        anel(x, y, 27, 38, 112, 248, kTinta, 0.38f);
        aro(x, y, 32.5f, 13, 100,
            [&](int i) { return (float)i / 13 < calor ? Marca{k, 1.0f} : Marca{kOsso, 0.3f}; }, {240, 120, 3, 7, 7});
    }
    // O mesmo anel da mineracao. So' acende quando soltar ja' dispara, e cheio as marcas crescem.
    if (const float carga = laser_charge(); carga > 0.0f) {
        const bool vale = carga >= kLeastLaserCharge, cheio = carga >= 1.0f;
        anel(x, y, 17, cheio ? 33.0f : 31.0f, 0, 360, kTinta, 0.34f);
        aro(x, y, 24, 24, 6, aceso(carga, 24, vale ? kLume : kOsso, vale ? 1.0f : 0.6f, 0.26f),
            {0, 360, cheio ? 3.8f : 3.0f, cheio ? 11.0f : 8.0f, cheio ? 14.0f : 11.0f});
    }
    if (g_laser_hit_timer > 0) {
        for (int i = 0; i < 4; ++i) {
            const float a = (45 + i * 90) * DEG2RAD, c = std::cos(a), s = std::sin(a);
            linha(x + c * 11, y + s * 11, x + c * 21, y + s * 21, 2.6f, kOsso);
        }
    }
}

void desenhar_vida_inimigos() {
    for (const Creature& c : g_creatures) {
        if (c.hp_bar_timer <= 0) continue;
        const float dx = c.x - g_player.pos.x, dz = c.z - g_player.pos.y;
        const float desde = kVidaInimigoSegundos - c.hp_bar_timer;
        const float a = alfa_vida_inimigo(desde, std::sqrt(dx * dx + dz * dz));
        if (a <= 0) continue;
        const EnemyArchetype& tipo = enemy_archetype(c.type);
        float x = 0, y = 0;
        if (!projetar({c.x, c.y + 1.15f * tipo.scale, c.z}, x, y) || x < 40 || y < 40 || x > vw() - 40 || y > vh()) continue;
        const int porte = tipo.elite ? 3 : tipo.scale > 1.4f ? 2 : 1;
        static const float kLargura[] = {0, 56, 84, 132}, kAltura[] = {0, 4, 5, 6};
        const float w = kLargura[porte], h = kAltura[porte];
        const float v = std::clamp((float)c.hp / std::max(1, c.max_hp), 0.0f, 1.0f);
        if (porte > 1) {
            const bool blindado = tipo.defense >= 5;
            const float s = medir(tipo.name, kTxRotulo);
            capsula(x - s / 2 - (blindado ? 27.0f : 12.0f), y - 31, s + (blindado ? 41.0f : 24.0f), 26, 0.66f * a);
            txt(tipo.name, x + (blindado ? 11.0f : 0.0f), y - 11, {kTxRotulo, kOsso, 0.5f, 0, a});
            if (blindado) icone("escudo", x - s / 2 - 9, y - 18, 20, kOsso, a);
        }
        ret(x - w / 2 - 2, y - 2, w + 4, h + 4, kTinta, 0.72f * a);
        ret(x - w / 2, y, w, h, kOsso, 0.22f * a);
        ret(x - w / 2, y, w * v, h, kSinal, a);
        // Trecho branco: o que acabou de perder.
        const float perda = std::clamp((float)c.perda / std::max(1, c.max_hp), 0.0f, 1.0f - v);
        if (desde < 0.3f) ret(x - w / 2 + w * v, y, w * perda, h, kOsso, a);
        for (int i = 1; porte > 1 && i < 4; ++i) ret(x - w / 2 + w * i / 4 - 1, y, 2, h, kTinta, 0.8f * a);
    }
}

void desenhar_numeros_de_dano() {
    for (const DamageNumber& d : g_damage_numbers) {
        const float t = 1.0f - std::clamp(d.timer / kDamageNumberLife, 0.0f, 1.0f);
        const float sair = 1 - (1 - t) * (1 - t) * (1 - t);
        float x = 0, y = 0;
        if (!projetar({d.x, d.y, d.z}, x, y) || x < 0 || y < 40 || x > vw() || y > vh()) continue;
        num(std::to_string(d.amount), x + 36, y - 30 * sair, {kTxCorpo, kOsso, 0.5f, 0, 1.0f - t * t * t});
    }
}

void desenhar_dano() {
    const float cx = vw() / 2, cy = vh() / 2, raio = 0.36f * std::min(vw(), vh());
    const float yaw = g_camera.yaw * (kPi / 180.0f);
    for (const Golpe& g : g_hud.golpes) {
        if (g.resta <= 0) continue;
        const float frente = g.dir_x * -std::sin(yaw) + g.dir_z * -std::cos(yaw);
        const float lado = g.dir_x * std::cos(yaw) - g.dir_z * std::sin(yaw);
        const float ang = std::atan2(lado, frente) * RAD2DEG;
        const float a = std::min(1.0f, g.resta / 0.4f);

        // Faixa em arco com alfa por vertice: forte no meio, some nas pontas.
        constexpr int kPartes = 32;
        auto ponto = [&](float t, float r) {
            const float b = (ang + t * 26 - 90) * DEG2RAD;
            return Vector2{cx + std::cos(b) * r, cy + std::sin(b) * r};
        };
        auto vertice = [&](Vector2 p, float alfa) {
            rlColor4ub(kSinal.r, kSinal.g, kSinal.b, (unsigned char)(255 * std::clamp(alfa, 0.0f, 1.0f)));
            rlVertex2f(p.x, p.y);
        };
        rlCheckRenderBatchLimit(kPartes * 18);
        rlBegin(RL_TRIANGLES);
        for (int i = 0; i < kPartes; ++i) {
            const float t0 = 2.0f * i / kPartes - 1, t1 = 2.0f * (i + 1) / kPartes - 1;
            const float e0 = 16 * (1 - t0 * t0), e1 = 16 * (1 - t1 * t1);
            const float f0 = a * (0.95f - 0.75f * std::fabs(t0)), f1 = a * (0.95f - 0.75f * std::fabs(t1));
            const float de0 = raio - e0 * 0.45f, de1 = raio - e1 * 0.45f, ate0 = raio + e0, ate1 = raio + e1;
            // nucleo e as duas franjas de suavizacao
            const float r0[3][2] = {{de0, ate0}, {ate0, ate0 + 1.5f}, {de0 - 1.5f, de0}};
            const float r1[3][2] = {{de1, ate1}, {ate1, ate1 + 1.5f}, {de1 - 1.5f, de1}};
            const float k[3][2] = {{1, 1}, {1, 0}, {0, 1}};
            for (int q = 0; q < 3; ++q) {
                const Vector2 p00 = ponto(t0, r0[q][0]), p01 = ponto(t0, r0[q][1]);
                const Vector2 p10 = ponto(t1, r1[q][0]), p11 = ponto(t1, r1[q][1]);
                vertice(p00, f0 * k[q][0]); vertice(p01, f0 * k[q][1]); vertice(p11, f1 * k[q][1]);
                vertice(p00, f0 * k[q][0]); vertice(p11, f1 * k[q][1]); vertice(p10, f1 * k[q][0]);
            }
        }
        rlEnd();

        rlPushMatrix();
        rlTranslatef(cx, cy, 0);
        rlRotatef(ang, 0, 0, 1);
        tri(0, -raio - 46, 18, -raio - 24, -18, -raio - 24, kTinta, 0.6f * a);
        tri(0, -raio - 41, 13, -raio - 26, -13, -raio - 26, kOsso, a);
        rlPopMatrix();
    }
}

}  // namespace ui
