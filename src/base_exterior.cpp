#include "base_exterior.h"

#include "raylib_platform.h"
#include "math_core.h"          // Vec3, kPi, clamp01, kHeightScale
#include "terrain_surface.h"
#include "noise.h"              // lerp
#include "blocks.h"             // Block
#include "world.h"              // World, g_world, object_block_at
#include "camera.h"             // g_camera
#include "player_physics.h"     // get_player_render_pos
#include "render_primitives.h"  // g_frame_terrain_horizon, render_porthole_3d, render_glow_disc_3d
#include "sky.h"                // compute_night_alpha (vigias acesas de noite)
#include "interiors.h"          // kInteriors (as escotilhas ficam onde as portas estao)
#include "game_clock.h"
#include "game_state.h"         // kDayLength
#include "campaign/campaign.h"  // base as escuras

#include <algorithm>
#include <cmath>

extern int   g_base_x;
extern int   g_base_y;
extern float g_day_time;

// ============= A TABELA =============
// Composicao vinda das fotos de referencia (a base real "Mars Base 1" em Gansu): um DOMO central
// grande como nucleo, modulos cilindricos de tamanhos diferentes em volta, ligados por
// corredores-tubo curtos, mais area tecnica (tanques, paineis solares, mastros). Volumes grandes e
// poucos, nao muitos comodinhos.
//
// door_deg casa com as alcovas de kInteriors: azimute medido de +Z (0) pra +X (90), o mesmo
// referencial de axis_deg. N = 180, L = 90, S = 0, O = 270.
static constexpr float kNoDoor = -1000.0f;

const ExtPiece kExterior[] = {
    // ---- NUCLEO: domo central grande ----
    { ExtShape::Drum,   0,   0,  10.0f, 4.0f, 0, 0,   0.85f, 10, kNoDoor, 0.00f },

    // ---- 4 MODULOS PRINCIPAIS: cilindros com topo em domo, alturas diferentes ----
    { ExtShape::Drum,   0, -26,   5.0f, 6.5f, 0, 0,   0.55f,  6,  180.0f, 0.05f },  // N controle (torre)
    { ExtShape::Drum,  26,   0,   5.0f, 4.5f, 0, 0,   0.60f,  6,   90.0f, 0.00f },  // L laboratorio
    { ExtShape::Drum,   0,  26,   5.0f, 4.5f, 0, 0,   0.60f,  6,    0.0f, 0.00f },  // S eclusa (entrada)
    { ExtShape::Drum, -26,   0,   5.0f, 4.5f, 0, 0,   0.60f,  6,  270.0f, 0.00f },  // O dormitorio

    // ---- 4 CORREDORES-TUBO: nucleo -> modulo ----
    { ExtShape::Tube,   0, -16,   1.9f, 2.6f, 12.0f, 180.0f, 0, 0, kNoDoor, 0.18f },
    { ExtShape::Tube,  16,   0,   1.9f, 2.6f, 12.0f,  90.0f, 0, 0, kNoDoor, 0.18f },
    { ExtShape::Tube,   0,  16,   1.9f, 2.6f, 12.0f,   0.0f, 0, 0, kNoDoor, 0.18f },
    { ExtShape::Tube, -16,   0,   1.9f, 2.6f, 12.0f, 270.0f, 0, 0, kNoDoor, 0.18f },

    // ---- 2 MODULOS TECNICOS DIAGONAIS (quebram a simetria em cruz) ----
    { ExtShape::Drum,  18, -18,   4.0f, 3.8f, 0, 0,   0.70f,  5,    0.0f, 0.02f },  // NE estufa
    { ExtShape::Drum, -18,  18,   4.0f, 3.8f, 0, 0,   0.70f,  5,  180.0f, 0.02f },  // SO oficina
    // Tubos ligando os diagonais aos tubos axiais.
    // centro 8 / comprimento 13 (era 9 / 10): span x 1.5..14.5, encostando no tubo axial (que ocupa
    // x -1.9..1.9) de um lado e no tambor diagonal (borda em 14) do outro. Com 9/10 o span era
    // 4..14 e sobrava um vao de 2.1 tiles: o tubo acabava NO AR, e como draw_tube nao tinha tampa
    // de ponta dava pra olhar dentro do cilindro aberto - era o "tunel que nao termina".
    { ExtShape::Tube,   8, -18,   1.6f, 2.4f, 13.0f,  90.0f, 0, 0, kNoDoor, 0.18f },
    { ExtShape::Tube,  -8,  18,   1.6f, 2.4f, 13.0f, 270.0f, 0, 0, kNoDoor, 0.18f },

    // ---- AREA TECNICA: tanques de pressao ----
    { ExtShape::Drum,  13,  13,   2.4f, 3.0f, 0, 0,   0.95f,  0, kNoDoor, 0.35f },
    { ExtShape::Drum,  16,  16,   2.4f, 3.0f, 0, 0,   0.95f,  0, kNoDoor, 0.35f },
    { ExtShape::Drum, -13, -13,   2.4f, 3.0f, 0, 0,   0.95f,  0, kNoDoor, 0.35f },
    { ExtShape::Drum, -16, -16,   2.4f, 3.0f, 0, 0,   0.95f,  0, kNoDoor, 0.35f },

    // ---- MASTROS / ANTENAS: silhueta ----
    { ExtShape::Mast,   9, -12,   0.45f, 11.0f, 0, 0, 0, 0, kNoDoor, 0.50f },
    { ExtShape::Mast, -12,  -9,   0.45f,  9.0f, 0, 0, 0, 0, kNoDoor, 0.50f },
    { ExtShape::Mast,  12,   9,   0.45f, 13.0f, 0, 0, 0, 0, kNoDoor, 0.50f },
    { ExtShape::Mast, -26, -20,   0.45f, 10.0f, 0, 0, 0, 0, kNoDoor, 0.50f },

    // ---- PAINEIS SOLARES: fazenda de energia, so' desenho (pernas finas nao viram casca) ----
    // OS 3 PAINEIS SOLARES DECORATIVOS FORAM REMOVIDOS. Eram geometria pura (14 tiles de
    // comprimento cada) que produzia ZERO energia - base_annex_contains ate os pula. O jogador
    // abria o menu, construia um Painel Solar e nao conseguia dizer o que havia mudado, porque a
    // base ja estava cercada de paineis: "esta confuso, pois ao redor da base ja tem paineis
    // solares! E o que muda quando construo um?".
    // Agora o UNICO painel solar que existe no mundo e' um que o jogador construiu, e ele aparece
    // num slot do anel que estava visivelmente vazio. Custo: a base perde 3 pecas de decoracao -
    // continua com tambores, domos, tubos, tanques, mastros e escotilhas.
};
const int kExteriorCount = (int)(sizeof(kExterior) / sizeof(kExterior[0]));

// axis_deg -> vetor unitario no plano. 0 = +Z, 90 = +X (mesma convencao de Player::rotation).
static void axis_vec(float deg, float& ox, float& oz) {
    float r = deg * (kPi / 180.0f);
    ox = std::sin(r);
    oz = std::cos(r);
}

// ============= COLISAO =============
void base_exterior_stamp(World& world, int cx, int cz, int pad_h) {
    // UNIAO, nao sobrescrita: onde duas pecas se cruzam vale a MAIS ALTA. Antes esta funcao esvaziava
    // a coluna e reescrevia, e como os tubos sao estampados depois dos modulos, cada tubo CAVAVA um
    // rego de 3 de altura dentro do modulo que ele encosta - um vao de 5.7 de profundidade debaixo da
    // cupula desenhada, aberto por cima, onde o jogador descia de jetpack. Medido: deficit 5.70 no
    // modulo norte. Uniao e' a regra certa: peca sobreposta nunca abaixa o que ja existe.
    auto column = [&](int tx, int tz, int layers) {
        if (!world.in_bounds(tx, tz)) return;
        if (layers <= 0) return;
        int have = world.stack_height_at(tx, tz);
        if (have >= layers) return;   // ja ha algo mais alto aqui - nao rebaixa
        world.set_height(tx, tz, (int16_t)pad_h);
        if (object_block_at(world, tx, tz) != Block::Air) world.set(tx, tz, Block::Air);
        world.set_ground(tx, tz, Block::BaseFloor);
        world.set(tx, tz, Block::BaseFloor);
        for (int l = have; l < layers; ++l) world.stack_push(tx, tz, Block::BaseShell);
    };

    for (int i = 0; i < kExteriorCount; ++i) {
        const ExtPiece& p = kExterior[i];
        // Painel solar nao ganha casca: sao pernas finas e um plano inclinado no ar. Uma casca ali
        // seria um cubo solido invisivel debaixo do painel - parede invisivel, exatamente o que o
        // jogador rejeitou. Da' pra andar e voar por baixo dele.
        if (p.shape == ExtShape::Solar) continue;

        if (p.shape == ExtShape::Drum || p.shape == ExtShape::Mast) {
            // Casca 0.5 tile MENOR que o desenho (ver a nota de margem em base_exterior.h).
            float rr = std::max(0.5f, p.radius - 0.5f);
            // A casca ACOMPANHA O DOMO DO TOPO, em degraus. Antes ela parava na altura do corpo e o
            // domo era so' desenho, sem colisao: pousando de jetpack em cima de um modulo, o jogador
            // atravessava o domo e ficava DENTRO dele, olhando a casca por dentro. Era o mesmo bug
            // "atravessa tetos" ressurgindo nas calotas - e como a camera ficava dentro de uma casca
            // que cobre a tela inteira, tambem derrubava o FPS pra ~11.
            // Perfil calculado com o raio DESENHADO (nao rr), pra o degrau casar com a curva visivel.
            float dome_h = p.radius * p.dome_ratio;
            int span = (int)rr + 1;
            for (int dz = -span; dz <= span; ++dz)
                for (int dx = -span; dx <= span; ++dx) {
                    float d2 = (float)(dx * dx + dz * dz);
                    if (d2 > rr * rr) continue;
                    float t = clamp01(std::sqrt(d2) / std::max(0.001f, p.radius));
                    float h = p.height + dome_h * std::sqrt(std::max(0.0f, 1.0f - t * t));
                    int layers = std::max(1, (int)std::lround(h));
                    column(cx + (int)std::lround(p.dx) + dx, cz + (int)std::lround(p.dz) + dz, layers);
                }
        } else {  // Tube
            float ax, az;
            axis_vec(p.axis_deg, ax, az);
            float px = -az, pz = ax;             // perpendicular
            float rr = std::max(0.5f, p.radius - 0.5f);
            // Altura da casca = TOPO DESENHADO do tubo (eixo em h*0.55, mais o raio), nao p.height.
            // Com p.height a casca ficava mais baixa que o cilindro desenhado, e andando em cima do
            // tubo o tronco do jogador atravessava o desenho.
            int layers = std::max(1, (int)std::lround(p.height * 0.55f + p.radius));
            int steps = (int)std::lround(p.len) + 1;
            int wspan = (int)rr;
            for (int s = 0; s <= steps; ++s) {
                float t = (float)s - p.len * 0.5f;
                for (int w = -wspan; w <= wspan; ++w) {
                    int tx = cx + (int)std::lround(p.dx + ax * t + px * (float)w);
                    int tz = cz + (int)std::lround(p.dz + az * t + pz * (float)w);
                    column(tx, tz, layers);
                }
            }
        }
    }

    // ---- PATAMAR DE PORTA (nao alcova) ----
    // O tile onde o jogador fica pra usar a porta ja esta FORA da casca (kInteriors poe a distancia
    // 6 de um modulo de raio 5), entao aqui nao se escava nada - so' se garante piso nivelado e
    // limpo nele e nos vizinhos, pra a aproximacao nao ter degrau nem pedra no caminho.
    //
    // Nao existe entalhe na fachada de proposito: um tile esvaziado na parede viraria um POCO do chao
    // ao topo do modulo (uma coluna tem UMA pilha que comeca no terreno - nao da' pra ter solido em
    // cima e vazio embaixo), e o jogador descia nele de jetpack pra dentro da parede desenhada.
    for (int i = 0; i < kInteriorCount; ++i) {
        const InteriorDef& d = kInteriors[i];
        if (d.door_facing_deg <= -900.0f) continue;   // ambiente interno puro: nao tem porta externa
        float ax, az;
        axis_vec(d.door_facing_deg, ax, az);
        float px = -az, pz = ax;
        for (int w = -1; w <= 1; ++w) {
            for (int fwd = 0; fwd <= 2; ++fwd) {
                int tx = cx + d.door_dx + (int)std::lround(px * (float)w + ax * (float)fwd);
                int tz = cz + d.door_dz + (int)std::lround(pz * (float)w + az * (float)fwd);
                if (!world.in_bounds(tx, tz)) continue;
                if (world.stack_height_at(tx, tz) > 0) continue;   // nunca fura a casca
                world.set_height(tx, tz, (int16_t)pad_h);
                if (object_block_at(world, tx, tz) != Block::Air) world.set(tx, tz, Block::Air);
                world.set_ground(tx, tz, Block::LandingPad);
                world.set(tx, tz, Block::LandingPad);
            }
        }
    }
}

// ============= DESENHO =============
namespace {

// Uma borda de anel: altura, raio e a normal ali (parte radial e parte vertical).
struct Rim { float y, r, nr, ny; };

// Anel de quads entre duas circunferencias horizontais - o tijolo de todo cilindro/domo aqui. A normal
// por vertice faz a luz correr redonda em vez de facetada.
void ring(float cx, float cz, const Rim& lo, const Rim& hi, int seg, float r, float g, float b) {
    auto put = [&](const Rim& rim, float c, float s) {
        rlNormal3f(c * rim.nr, rim.ny, s * rim.nr);
        rlVertex3f(cx + c * rim.r, rim.y, cz + s * rim.r);
    };
    rlBegin(RL_QUADS);
    rlColor4f(r, g, b, 1.0f);
    float c0 = 1.0f, s0 = 0.0f;
    for (int i = 1; i <= seg; ++i) {
        const float u = (float)i / (float)seg * 2.0f * kPi;
        const float c1 = std::cos(u), s1 = std::sin(u);
        put(lo, c0, s0); put(lo, c1, s1); put(hi, c1, s1); put(hi, c0, s0);
        c0 = c1; s0 = s1;
    }
    rlEnd();
    rlNormal3f(0.0f, 0.0f, 0.0f);
}

void cylinder(float cx, float cz, float y0, float y1, float radius, int seg, float r, float g, float b) {
    ring(cx, cz, {y0, radius, 1.0f, 0.0f}, {y1, radius, 1.0f, 0.0f}, seg, r, g, b);
}

// Cilindro vertical liso com topo em domo.
//
// A PAREDE E' CONTINUA - nao existe mais recorte de vao. Antes eu abria um buraco no cilindro no
// azimute da porta e punha a escotilha no meio dele: o resultado era um disco cinza gigante
// FLUTUANDO num rasgo negro, sem parede em volta. A escotilha e' uma PORTA FECHADA aplicada sobre a
// parede (e' assim na foto de referencia: um portao redondo sobre casco branco liso), e a alcova de
// bloco na frente dela e' onde o jogador se posiciona. Quem atravessa e' a transicao, nao o desenho.
void draw_drum(float wx, float wz, float base_y, float radius, float body_h, float dome_ratio,
               float r, float g, float b, int seg) {
    cylinder(wx, wz, base_y, base_y + body_h, radius, seg, r, g, b);
    // Nervura unica na junta do meio, quase rente: quatro delas liam como colmeia, nao como casco.
    const float mid = base_y + body_h * 0.5f;
    cylinder(wx, wz, mid - 0.06f, mid + 0.06f, radius + 0.05f, seg, r * 0.80f, g * 0.82f, b * 0.86f);
    // Cinta de base (a "sapata" que assenta no solo) - esconde a costura com o terreno.
    cylinder(wx, wz, base_y, base_y + 0.30f, radius + 0.16f, seg, r * 0.55f, g * 0.57f, b * 0.62f);

    const float dome_h = radius * dome_ratio;
    if (dome_h <= 0.05f) return;
    const int lat = std::max(3, (int)(6.0f * dome_ratio) + 3);
    auto rim = [&](int i) {
        const float p = (float)i / (float)lat * (kPi * 0.5f), c = std::cos(p), s = std::sin(p);
        const float n = 1.0f / std::sqrt(c * c * dome_ratio * dome_ratio + s * s);
        return Rim{base_y + body_h + s * dome_h, c * radius, c * dome_ratio * n, s * n};
    };
    for (int i = 0; i < lat; ++i) ring(wx, wz, rim(i), rim(i + 1), seg, r, g, b);
}

// Cilindro horizontal (corredor). Aneis de reforco a cada ~2.5 de comprimento.
void draw_tube(float wx, float wz, float base_y, float radius, float h,
               float len, float axis_deg, float r, float g, float b) {
    float ax, az;
    axis_vec(axis_deg, ax, az);
    const float px = -az, pz = ax;
    const int seg = 16;
    const int slices = std::max(2, (int)(len / 1.6f));
    const float cy = base_y + h * 0.55f;   // eixo do tubo, um pouco acima do meio (parece apoiado)
    auto put = [&](float t, float rr, float u) {
        const float c = std::cos(u), s = std::sin(u);
        rlNormal3f(px * c, s, pz * c);
        rlVertex3f(wx + ax * t + px * c * rr, cy + s * rr, wz + az * t + pz * c * rr);
    };
    for (int s = 0; s < slices; ++s) {
        const float t0 = -len * 0.5f + len * (float)s / (float)slices;
        const float t1 = -len * 0.5f + len * (float)(s + 1) / (float)slices;
        const bool rib = (s % 2) == 0;
        const float rr = radius * (rib ? 1.10f : 1.0f), shade = rib ? 0.80f : 1.0f;
        rlBegin(RL_QUADS);
        rlColor4f(r * shade, g * shade, b * shade, 1.0f);
        for (int i = 0; i < seg; ++i) {
            const float u0 = (float)i / (float)seg * 2.0f * kPi;
            const float u1 = (float)(i + 1) / (float)seg * 2.0f * kPi;
            put(t0, rr, u0); put(t1, rr, u0); put(t1, rr, u1); put(t0, rr, u1);
        }
        rlEnd();
    }
    rlNormal3f(0.0f, 0.0f, 0.0f);
    // TAMPAS DE PONTA: sem elas o cilindro e' um tubo ABERTO, e como o backface culling esta
    // desligado da' pra olhar dentro dele - era metade do bug "tunel que nao termina" (a outra metade
    // era o tubo diagonal nao alcancar o axial, ver kExterior). Uma tampa em leque nas duas pontas.
    rlBegin(RL_TRIANGLES);
    rlColor4f(r * 0.62f, g * 0.64f, b * 0.66f, 1.0f);
    for (float t : {-len * 0.5f, len * 0.5f}) {
        const float ex = wx + ax * t, ez = wz + az * t;
        for (int i = 0; i < seg; ++i) {
            const float u0 = (float)i / (float)seg * 2.0f * kPi;
            const float u1 = (float)(i + 1) / (float)seg * 2.0f * kPi;
            rlVertex3f(ex, cy, ez);
            rlVertex3f(ex + px * (std::cos(u0) * radius), cy + std::sin(u0) * radius,
                       ez + pz * (std::cos(u0) * radius));
            rlVertex3f(ex + px * (std::cos(u1) * radius), cy + std::sin(u1) * radius,
                       ez + pz * (std::cos(u1) * radius));
        }
    }
    rlEnd();
}

void draw_mast(float wx, float wz, float base_y, float radius, float h, float r, float g, float b) {
    const float ty = base_y + h;
    ring(wx, wz, {base_y, radius, 1.0f, 0.0f}, {ty, radius * 0.55f, 1.0f, 0.0f}, 8, r, g, b);
    // Prato de antena no topo, inclinado - um quad simples le como parabolica a distancia.
    rlBegin(RL_QUADS);
    rlColor4f(0.82f, 0.84f, 0.88f, 1.0f);
    rlVertex3f(wx - 1.0f, ty, wz - 0.3f);
    rlVertex3f(wx + 1.0f, ty, wz - 0.3f);
    rlVertex3f(wx + 0.8f, ty + 1.3f, wz + 0.5f);
    rlVertex3f(wx - 0.8f, ty + 1.3f, wz + 0.5f);
    rlEnd();
    // 3 estais.
    rlBegin(RL_LINES);
    rlColor4f(0.25f, 0.26f, 0.28f, 0.9f);
    for (int i = 0; i < 3; ++i) {
        const float a = (float)i / 3.0f * 2.0f * kPi;
        rlVertex3f(wx, base_y + h * 0.75f, wz);
        rlVertex3f(wx + std::cos(a) * h * 0.35f, base_y, wz + std::sin(a) * h * 0.35f);
    }
    rlEnd();
}

// Fazenda solar: plano azul-escuro inclinado sobre pernas finas. Sem casca de colisao (ver
// base_exterior_stamp) - da' pra andar e voar por baixo.
void draw_solar(float wx, float wz, float base_y, float half_w, float h, float len, float axis_deg) {
    float ax, az;
    axis_vec(axis_deg, ax, az);
    const float px = -az, pz = ax;
    const int panels = std::max(2, (int)(len / 4.0f));
    for (int i = 0; i < panels; ++i) {
        const float t = -len * 0.5f + len * ((float)i + 0.5f) / (float)panels;
        const float pw = len / (float)panels * 0.42f;
        const float bx = wx + ax * t, bz = wz + az * t;
        // Painel inclinado: borda baixa no lado -perp, alta no +perp.
        const float y_lo = base_y + h * 0.55f, y_hi = base_y + h;
        rlBegin(RL_QUADS);
        rlColor4f(0.16f, 0.20f, 0.42f, 1.0f);
        rlVertex3f(bx - ax * pw + px * -half_w, y_lo, bz - az * pw + pz * -half_w);
        rlVertex3f(bx + ax * pw + px * -half_w, y_lo, bz + az * pw + pz * -half_w);
        rlVertex3f(bx + ax * pw + px *  half_w, y_hi, bz + az * pw + pz *  half_w);
        rlVertex3f(bx - ax * pw + px *  half_w, y_hi, bz - az * pw + pz *  half_w);
        rlEnd();
        for (float s : {-1.0f, 1.0f}) {
            cylinder(bx + px * (half_w * 0.6f * s), bz + pz * (half_w * 0.6f * s),
                     base_y, (s < 0.0f) ? y_lo : y_hi, 0.10f, 6, 0.40f, 0.41f, 0.44f);
        }
    }
}

// Vigias e escotilha: chapas coladas no casco, sem sombra propria que se veja.
void draw_drum_openings(const ExtPiece& p, float wx, float wz, float base_y, float night) {
    const Vec2 rp = get_player_render_pos();
    const bool has_door = p.door_deg > -900.0f;
    // Azimute da escotilha (u medido de +X pra +Z). door_deg e' medido de +Z pra +X, entao
    // u = pi/2 - rad.
    float u = kPi * 0.5f - p.door_deg * (kPi / 180.0f);
    while (u < 0.0f) u += 2.0f * kPi;
    const float half = std::atan2(1.9f, std::max(1.0f, p.radius));

    // Vigias em volta do corpo, na altura dos olhos. Acesas de noite - e' o que faz a base parecer
    // habitada de longe. Sao a peca mais cara do modelo (~32 quads cada, e ha ~40 delas); alem de 75
    // tiles cada uma ocupa poucos pixels e some sem perda visivel.
    const float pdx = rp.x - wx, pdz = rp.y - wz;
    const bool near_enough = (pdx * pdx + pdz * pdz) < 75.0f * 75.0f;
    for (int k = 0; near_enough && k < p.portholes; ++k) {
        const float pu = (float)k / (float)std::max(1, p.portholes) * 2.0f * kPi + 0.2f;
        if (has_door && std::fabs(std::atan2(std::sin(pu - u), std::cos(pu - u))) < half + 0.25f)
            continue;
        const Vec3 c{wx + std::cos(pu) * (p.radius + 0.06f), base_y + p.height * 0.55f,
                     wz + std::sin(pu) * (p.radius + 0.06f)};
        render_porthole_3d(c, pu, 0.42f, 0.14f,
                           0.46f, 0.66f, 0.80f, 0.66f,
                           0.52f, 0.55f, 0.60f, 12, 8, night * 0.85f);
    }
    if (!has_door) return;

    // ESCOTILHA: portao redondo FECHADO aplicado sobre a parede continua, pela funcao COMPARTILHADA
    // com o interior - era o pedido "a porta de saida nao parece com a porta de entrada". +2.05 nos
    // dois lados: com 1.45 o terco de baixo do portao ficava enterrado no chao.
    const float px = std::cos(u), pz = std::sin(u);
    render_airlock_hatch_3d({wx + px * (p.radius + 0.05f), base_y + 2.05f,
                             wz + pz * (p.radius + 0.05f)}, u, 1.55f, night * 0.35f);
    // Soleira: uma faixa clara no chao na frente da porta, marcando a alcova. E' o sinal visual de
    // "entra aqui" a distancia.
    const float tx0 = wx + px * (p.radius - 0.2f), tz0 = wz + pz * (p.radius - 0.2f);
    const float ox = -pz, oz = px;
    rlBegin(RL_QUADS);
    rlColor4f(0.72f, 0.60f, 0.18f, 0.9f);
    rlVertex3f(tx0 + ox * 1.6f, base_y + 0.03f, tz0 + oz * 1.6f);
    rlVertex3f(tx0 - ox * 1.6f, base_y + 0.03f, tz0 - oz * 1.6f);
    rlVertex3f(tx0 - ox * 1.6f + px * 2.4f, base_y + 0.03f, tz0 - oz * 1.6f + pz * 2.4f);
    rlVertex3f(tx0 + ox * 1.6f + px * 2.4f, base_y + 0.03f, tz0 + oz * 1.6f + pz * 2.4f);
    rlEnd();
}

// As pecas da base, menos as luzes.
void draw_hull(gfx::Pass pass, float cx, float base_y, float cz) {
    const float night = compute_night_alpha(std::fmod(g_day_time, kDayLength) / kDayLength);
    for (int i = 0; i < kExteriorCount; ++i) {
        const ExtPiece& p = kExterior[i];
        const float wx = cx + p.dx, wz = cz + p.dz;
        const float reach = std::hypot(std::max(p.radius, p.len * 0.5f), p.height * 0.5f + p.radius * p.dome_ratio);
        if (!gfx::visible({wx, base_y + p.height * 0.5f, wz}, reach + 1.5f)) continue;

        // CAMERA DENTRO DA PECA: nao desenha. A camera fica ~4.8 atras do jogador, entao andando
        // rente a um modulo ela entra no volume - e uma casca vista por dentro cobre a tela INTEIRA,
        // com todos os quads dela sobrepostos. No passe de sombra a peca continua valendo: a sombra
        // dela nao pode sumir do chao porque a camera entrou.
        if (pass != gfx::Pass::Shadow && p.shape != ExtShape::Tube) {
            const float cdx = g_camera.position.x - wx, cdz = g_camera.position.z - wz;
            const float top = base_y + p.height + p.radius * p.dome_ratio + 0.5f;
            if (cdx * cdx + cdz * cdz < (p.radius + 0.6f) * (p.radius + 0.6f) &&
                g_camera.position.y > base_y - 1.0f && g_camera.position.y < top) continue;
        }

        // Casco: branco-osso, escurecendo com `tint` pras pecas tecnicas (tubos, tanques, mastros).
        const float r = lerp(0.80f, 0.46f, p.tint), g = lerp(0.79f, 0.47f, p.tint), b = lerp(0.79f, 0.50f, p.tint);
        switch (p.shape) {
            case ExtShape::Drum:
                draw_drum(wx, wz, base_y, p.radius, p.height, p.dome_ratio, r, g, b,
                          std::max(20, (int)(p.radius * 4.0f)));
                if (pass != gfx::Pass::Shadow) draw_drum_openings(p, wx, wz, base_y, night * campaign::base_light(p.dx, p.dz));
                break;
            case ExtShape::Tube:
                draw_tube(wx, wz, base_y, p.radius, p.height, p.len, p.axis_deg, r, g, b);
                break;
            case ExtShape::Mast:
                draw_mast(wx, wz, base_y, p.radius, p.height, r, g, b);
                break;
            case ExtShape::Solar:
                draw_solar(wx, wz, base_y, p.radius, p.height, p.len, p.axis_deg);
                break;
        }
    }
}

} // namespace

void base_exterior_draw(gfx::Pass pass) {
    if (!g_world) return;

    Vec2 rp = get_player_render_pos();
    float bdx = rp.x - (float)g_base_x, bdz = rp.y - (float)g_base_y;
    // Corte de distancia: o MENOR entre o teto proprio e o alcance do terreno neste quadro (que varia
    // com zoom e altitude). Desenhada alem do terreno, a base aparecia contra o ceu, por cima da crista
    // que devia esconde-la ("estou vendo a base do outro lado do vulcao pela fumaca").
    float cut = std::min(190.0f, g_frame_terrain_horizon);
    if (bdx * bdx + bdz * bdz > cut * cut) return;
    // Dentro de um interior nao se desenha o exterior: as salas ficam a ~1200 tiles, entao isto e'
    // so' uma guarda de clareza (o corte acima ja resolveria).
    if (interior_at(rp.x, rp.y) >= 0) return;

    const float cx = (float)g_base_x, cz = (float)g_base_y;
    const float base_y = terrain_surface_y(*g_world, (float)g_base_x, (float)g_base_y);

    if (pass == gfx::Pass::Transparent) {
        // Luzes de baliza vermelhas no topo dos mastros.
        gfx::begin_glow();
        const float blink = 0.45f + 0.55f * std::fabs(std::sin(animation_cycle(1.7)));
        for (int i = 0; i < kExteriorCount; ++i) {
            const ExtPiece& p = kExterior[i];
            if (p.shape != ExtShape::Mast) continue;
            render_glow_disc_3d({cx + p.dx, base_y + p.height + 1.45f, cz + p.dz}, 0.55f,
                                1.0f, 0.22f, 0.18f, blink * 0.75f * campaign::base_light(p.dx, p.dz), 10);
        }
        gfx::end_glow();
        return;
    }

    rlSetTexture(rlGetTextureIdDefault());   // NAO rlSetTexture(0): pra id 0 o rlgl nao troca nada
    if (pass == gfx::Pass::Shadow) {
        static gfx::ShadowCache shadow;
        const uint64_t place = ((uint64_t)(uint32_t)g_base_x << 32) ^ ((uint64_t)(uint32_t)g_base_y << 16) ^ (uint16_t)g_world->height_at(g_base_x, g_base_y);
        shadow.draw(place, [&] { draw_hull(pass, cx, base_y, cz); });
        return;
    }
    draw_hull(pass, cx, base_y, cz);
}

// Ver comentario da declaracao em base_exterior.h. Posicoes casadas com os mastros e o nucleo de
// kExterior, pra a luz sair de onde ha um poste desenhado.
const BaseFlood kBaseFloods[] = {
    {   0.0f,   0.0f, 13.0f, 1.00f, 0.95f, 0.86f, 26.0f, 0.55f },  // nucleo: ilumina o miolo
    {   9.0f, -12.0f, 12.0f, 1.00f, 0.94f, 0.84f, 22.0f, 0.42f },  // mastro NE
    { -12.0f,  -9.0f, 10.0f, 1.00f, 0.94f, 0.84f, 22.0f, 0.42f },  // mastro NO
    {  12.0f,   9.0f, 14.0f, 1.00f, 0.94f, 0.84f, 22.0f, 0.42f },  // mastro SE
    {   0.0f,  30.0f,  5.0f, 1.00f, 0.88f, 0.70f, 18.0f, 0.45f },  // eclusa sul: a porta principal
};
const int kBaseFloodCount = (int)(sizeof(kBaseFloods) / sizeof(kBaseFloods[0]));
