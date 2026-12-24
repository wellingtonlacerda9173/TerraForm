#include "world_parts.h"

#include "raylib_platform.h"
#include "blocks.h"
#include "config_types.h"         // PlayerVisualConfig
#include "creatures.h"            // weapon_level, laser_cooldown_fraction
#include "inventory_crafting.h"   // g_selected
#include "math_core.h"
#include "noise.h"                // lerp
#include "objectives.h"           // objectives_legacy_complete
#include "player_physics.h"
#include "render_primitives.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern PlayerVisualConfig g_player_visual_cfg;
extern float g_player_oxygen;     // 0..100 (tanque do traje)
extern float g_temperature;

namespace {

// O astronauta neste quadro: a postura e' calculada uma vez, e corpo, chama e halos partem dela.
struct Astronaut {
    float px, py, pz;
    float sin_rot, cos_rot;      // frente = (sin, cos)
    float perp_x, perp_z;        // direita do personagem
    float yaw;
    float bob, breath, walk_weight, leg_swing, idle_sway, mine_impact, arm_bob;
    float suit_r, suit_g, suit_b;
    bool shadow;                 // passe de sombra: caixa simples, sem chanfro

    explicit Astronaut(bool shadow_pass);

    void draw_suit() const;
    void draw_jetpack() const;
    void draw_pistol() const;
    void draw_flame() const;     // fogo dos bocais
    void draw_halos() const;     // brilhos somados: bocais quentes e emissor da arma

    // Caixa girada com o corpo.
    void part(Vec3 center, float sx, float sy, float sz, float r, float g, float b) const {
        const auto draw = shadow ? render_box_oriented_3d : render_chamfered_box_3d;
        draw(center, sx, sy, sz, yaw, r, g, b, 1.0f);
    }
    // Ponto no referencial da mochila: (lado, altura, profundidade) -> mundo.
    Vec3 pack_point(float side, float up, float depth) const {
        const float back = 0.255f + depth;
        return {px - sin_rot * back + perp_x * side, py + 0.36f + bob + up, pz - cos_rot * back + perp_z * side};
    }
    // Ponto na arma, a partir da mao direita: (frente, altura, lado) -> mundo.
    Vec3 gun_point(float fwd, float up, float side) const {
        const float out = 0.28f + side;
        return {px + perp_x * out + sin_rot * fwd, py + 0.25f + bob + arm_bob + mine_impact * 0.05f + up,
                pz + perp_z * out + cos_rot * fwd};
    }
};

Astronaut::Astronaut(bool shadow_pass) : shadow(shadow_pass) {
    const Vec2 pos = get_player_render_pos();
    px = pos.x;
    pz = pos.y;                // Y do 2D = Z no 3D
    // Um pouco acima do solo (senao os pes afundam); nadando, o corpo afunda em parte na agua. Le
    // g_physics.in_water, que considera a ALTURA: testar o bloco embaixo afundava quem voa sobre o mar.
    py = get_player_render_y() + (g_physics.in_water ? -0.42f : 0.15f);

    const float rot = g_physics.render_rotation * (kPi / 180.0f);
    sin_rot = std::sin(rot);
    cos_rot = std::cos(rot);
    perp_x = cos_rot;
    perp_z = -sin_rot;
    yaw = std::atan2(sin_rot, cos_rot);

    // Animacao: andar com peso + respiracao + parado.
    const PlayerVisualConfig& v = g_player_visual_cfg;
    breath = std::sin(g_player.anim_frame * v.breathing_speed) * v.breathing_amp;
    idle_sway = std::sin(g_player.anim_frame * v.idle_sway_speed) * v.idle_sway_amp;
    const float walk_wave = std::sin(g_player.walk_timer * v.walk_bob_speed);
    walk_weight = std::fabs(std::sin(g_player.walk_timer * 0.5f * v.walk_bob_speed)) * v.walk_weight_amp * g_player.walk_blend;
    mine_impact = g_player.is_mining ? g_player.mine_anim : 0.0f;
    bob = breath + walk_wave * v.walk_bob_amp * g_player.walk_blend - walk_weight - mine_impact * 0.06f;
    leg_swing = walk_wave * 0.12f * g_player.walk_blend;
    arm_bob = g_player.is_mining ? std::sin(g_player.mine_anim * 20.0f + g_player.anim_frame * 4.0f) * 0.14f
                                   : breath * 0.35f;

    // Traje: gelo, poeira, dano e desgaste mudam a cor.
    const int tx = world_to_tile(px), tz = world_to_tile(pz);
    const Block surf = g_world->in_bounds(tx, tz) ? surface_block_at(*g_world, tx, tz) : Block::Dirt;
    float frost = smoothstep01(-35.0f, -65.0f, g_temperature) * v.suit_frost_strength;
    if (surf == Block::Snow || surf == Block::Ice) frost = std::min(1.0f, frost + 0.26f);
    const bool dusty = surf == Block::Dirt || surf == Block::Sand || surf == Block::Stone;
    const float dirt = dusty ? v.suit_dirt_strength : 0.0f;
    const float damage = clamp01((100.0f - (float)g_player.hp) / 100.0f) * v.suit_damage_strength;
    const float wear = v.suit_wear_strength;
    suit_r = clamp01(0.92f - wear * 0.12f - dirt * 0.16f - damage * 0.18f + frost * 0.12f);
    suit_g = clamp01(0.93f - wear * 0.11f - dirt * 0.14f - damage * 0.17f + frost * 0.12f);
    suit_b = clamp01(0.96f - wear * 0.08f - dirt * 0.10f - damage * 0.12f + frost * 0.16f);
}

// Pulso do emissor da arma: o nucleo e o halo batem juntos.
float pistol_tip_glow() { return 0.65f + 0.35f * std::sin(g_player.anim_frame * 6.0f); }

void Astronaut::draw_suit() const {
    // === CORPO (torso branco do astronauta - elipsoide, nao mais cubo. "personagem
    // muito quadrado", pedido do jogador: um torso e' mais alto/fundo que largo, entao
    // scale_y>1 (mais alto) e scale_z<1 (um pouco mais fino de frente pra tras) em vez de
    // uma esfera perfeita) ===
    render_sphere_3d(px, py + 0.30f + bob, pz, 0.24f, suit_r, suit_g, suit_b, 1.0f, 8, 12, 1.35f, 0.95f);

    // Ombros arredondados (2 esferas pequenas nos cantos superiores do torso) - quebra a
    // silhueta reta do cubo do torso ("personagem muito quadrado", pedido do jogador) sem
    // precisar redesenhar o traje inteiro.
    // Raio+offset pequenos de proposito: um raio de 0.15 a 0.20 do centro deixava a
    // esfera espiando bem alem da lateral do torso (meia-largura 0.225), lendo como
    // "gordinho"/ombreira inchada em vez de so' arredondar o canto - jogador reportou
    // isso depois do primeiro ajuste. Com raio 0.09 a 0.15 do centro, a borda da esfera
    // (0.15+0.09=0.24) fica só um pouco alem da lateral do torso, um arredondado sutil.
    float shoulder_side = 0.15f;
    render_sphere_3d(px - perp_x * shoulder_side, py + 0.46f + bob, pz - perp_z * shoulder_side,
                     0.09f, suit_r * 0.94f, suit_g * 0.94f, suit_b * 0.96f, 1.0f);
    render_sphere_3d(px + perp_x * shoulder_side, py + 0.46f + bob, pz + perp_z * shoulder_side,
                     0.09f, suit_r * 0.94f, suit_g * 0.94f, suit_b * 0.96f, 1.0f);

    // === CABECA (Capacete redondo de verdade, nao mais um cubo - mesmo pedido acima:
    // um capacete de astronauta e' a peca mais obviamente "deveria ser redonda" do
    // personagem) ===
    render_sphere_3d(px, py + 0.68f + bob, pz, 0.21f, suit_r * 0.98f, suit_g * 0.98f, suit_b, 1.0f);

    // Visor (bloco azul na frente da cabeca - vidro plano encaixado no capacete redondo,
    // continua reto de proposito, visor de capacete de verdade e' uma placa plana).
    float visor_dist = 0.12f;
    float vx = px + sin_rot * visor_dist;
    float vz = pz + cos_rot * visor_dist;
    render_cube_3d(vx, py + 0.68f + bob, vz, 0.22f, 0.10f, 0.35f, 0.75f, 0.95f, false);

    // Reflexo no visor.
    float refl_x = vx + sin_rot * 0.03f + cos_rot * 0.03f;
    float refl_z = vz + cos_rot * 0.03f - sin_rot * 0.03f;
    render_cube_3d(refl_x, py + 0.73f + bob, refl_z, 0.08f, 0.95f, 0.98f, 1.0f, g_player_visual_cfg.visor_reflect_alpha, false);

    // Mangueiras de oxigenio: da lateral BAIXA da mochila, subindo por fora e entrando no peito.
    // Eram 2 cubos soltos de 0.07 a meia altura, sem ligar nada a nada. Agora sao 3 segmentos por
    // lado com render_box_oriented_3d, girando com o corpo - le como mangueira ligada de verdade.
    {
        auto HP = [&](float side, float up, float depth) {
            return Vec3{px + perp_x * side + sin_rot * depth, py + up + bob,
                        pz + perp_z * side + cos_rot * depth};
        };
        for (float sgn : {-1.0f, 1.0f}) {
            // 1) sai da mochila pra fora
            part(HP(0.175f * sgn, 0.26f, -0.20f), 0.16f, 0.055f, 0.055f, 0.30f, 0.36f, 0.44f);
            // 2) sobe rente ao flanco
            part(HP(0.235f * sgn, 0.33f, -0.06f), 0.055f, 0.055f, 0.30f, 0.32f, 0.38f, 0.46f);
            // 3) entra no peito
            part(HP(0.16f * sgn, 0.33f, 0.115f), 0.20f, 0.05f, 0.05f, 0.30f, 0.36f, 0.44f);
            // Conector no peito.
            part(HP(0.075f * sgn, 0.33f, 0.155f), 0.05f, 0.05f, 0.05f, 0.62f, 0.56f, 0.26f);
        }
    }

    // Painel do peito.
    float chest_x = px + sin_rot * 0.16f;
    float chest_z = pz + cos_rot * 0.16f;
    render_cube_3d(chest_x, py + 0.30f + bob, chest_z, 0.12f, 0.10f, 0.14f, 0.18f, 0.98f, false);
    {
        gfx::Emissive bright;
        render_cube_3d(chest_x + perp_x * 0.030f, py + 0.31f + bob, chest_z + perp_z * 0.030f, 0.03f, 0.16f, 0.85f, 0.30f);
        render_cube_3d(chest_x - perp_x * 0.030f, py + 0.29f + bob, chest_z - perp_z * 0.030f, 0.03f, 0.90f, 0.24f, 0.18f);
    }

    // Lanterna do capacete. O facho dela no chao e' uma luz de verdade (lighting.cpp).
    const float lamp = clamp01(g_player_visual_cfg.headlamp_intensity);
    if (lamp > 0.0f) {
        gfx::Emissive bright(2.0f);
        render_cube_3d(px + sin_rot * 0.22f, py + 0.80f + bob, pz + cos_rot * 0.22f, 0.06f,
                       0.95f * lamp, 0.90f * lamp, 0.58f * lamp);
    }

    // === PERNAS (2 blocos pequenos animados) ===
    float leg_sep = 0.12f;
    
    // Perna esquerda
    float ll_x = px - perp_x * leg_sep + sin_rot * leg_swing + idle_sway * 0.4f;
    float ll_z = pz - perp_z * leg_sep + cos_rot * leg_swing;
    render_cube_3d(ll_x, py - 0.10f - walk_weight * 0.25f, ll_z, 0.18f, 0.25f, 0.27f, 0.30f);
    
    // Perna direita
    float rl_x = px + perp_x * leg_sep - sin_rot * leg_swing - idle_sway * 0.4f;
    float rl_z = pz + perp_z * leg_sep - cos_rot * leg_swing;
    render_cube_3d(rl_x, py - 0.10f - walk_weight * 0.25f, rl_z, 0.18f, 0.25f, 0.27f, 0.30f);
    
    // === BRACOS (2 blocos pequenos - animados se minerando) ===
    float arm_sep = 0.28f;
    
    // Braco esquerdo
    float la_x = px - perp_x * arm_sep;
    float la_z = pz - perp_z * arm_sep;
    render_cube_3d(la_x, py + 0.25f + bob - arm_bob, la_z, 0.15f, suit_r * 0.96f, suit_g * 0.96f, suit_b);
    
    // Braco direito
    float ra_x = px + perp_x * arm_sep;
    float ra_z = pz + perp_z * arm_sep;
    render_cube_3d(ra_x, py + 0.25f + bob + arm_bob + mine_impact * 0.05f, ra_z, 0.15f, suit_r * 0.96f, suit_g * 0.96f, suit_b);
}

void Astronaut::draw_jetpack() const {
    // === MOCHILA A JATO ===
    // 3a versao. A 1a era UM cubo cinza ("esta so um quadrado cinza"); a 2a virou um conjunto,
    // mas TODAS as pecas ainda eram cubos - render_cube_3d so' aceita um `size` unico, e cubos
    // posicionados por sin/cos continuam alinhados aos EIXOS DO MUNDO, entao a mochila ficava
    // torta quando o personagem olhava na diagonal. Agora usa render_box_oriented_3d
    // (render_primitives.h, adicionado pra isto): dimensoes independentes e giro em torno de Y,
    // igual ao resto do corpo. Isso e' o que permite chassi achatado, ombreiras, aletas e bocais
    // com proporcao de equipamento em vez de bloquinhos.
    const bool active = g_player.jetpack_active;
    const float fuel = clamp01(g_player.jetpack_fuel / 100.0f);

    auto P = [&](float side, float up, float depth) { return pack_point(side, up, depth); };

    // --- 1) Placa de encosto: fina e larga, colada nas costas. E' ela que faz a mochila
    //        parecer VESTIDA em vez de um bloco flutuando atras do torso. ---
    part(P(0.0f, 0.02f, -0.01f), 0.34f, 0.30f, 0.06f, 0.62f, 0.63f, 0.66f);

    // --- 2) Chassi principal: ACHATADO (largo e raso), com uma tampa mais clara em cima. ---
    float body_r = active ? 0.86f : 0.80f;
    float body_g = active ? 0.83f : 0.81f;
    float body_b = active ? 0.79f : 0.84f;
    part(P(0.0f, 0.00f, 0.085f), 0.30f, 0.34f, 0.16f, body_r, body_g, body_b);
    part(P(0.0f, 0.185f, 0.085f), 0.32f, 0.04f, 0.18f, 0.62f, 0.64f, 0.68f);
    // Grade de ventilacao: 3 ripas horizontais na face de tras.
    for (int k = 0; k < 3; ++k) {
        part(P(0.0f, 0.06f - (float)k * 0.055f, 0.17f), 0.20f, 0.022f, 0.02f, 0.34f, 0.35f, 0.38f);
    }

    // --- 3) 2 tanques cilindricos, com cinta escura no meio e valvula em cima. A capsula
    //        (esfera esticada) le como cilindro melhor que qualquer pilha de caixas. ---
    for (float sgn : {-1.0f, 1.0f}) {
        Vec3 t = P(0.145f * sgn, 0.015f, 0.11f);
        render_sphere_3d(t.x, t.y, t.z, 0.075f, 0.68f, 0.70f, 0.74f, 1.0f, 6, 9, 2.15f, 1.0f);
        // Cinta de reforco.
        part({t.x, t.y, t.z}, 0.17f, 0.032f, 0.17f, 0.26f, 0.27f, 0.30f);
        // Valvula + saida.
        part({t.x, t.y + 0.165f, t.z}, 0.07f, 0.05f, 0.07f, 0.34f, 0.36f, 0.40f);
        part({t.x, t.y + 0.20f, t.z}, 0.035f, 0.035f, 0.035f, 0.72f, 0.60f, 0.24f);
    }

    // --- 4) Coletor: tubo horizontal ligando as valvulas dos 2 tanques. ---
    part(P(0.0f, 0.185f, 0.11f), 0.30f, 0.045f, 0.045f, 0.40f, 0.42f, 0.46f);

    // --- 5) Aletas de dissipacao nas laterais: 2 de cada lado, finas e salientes. ---
    for (float sgn : {-1.0f, 1.0f}) {
        for (int k = 0; k < 2; ++k) {
            part(P(0.185f * sgn, 0.03f - (float)k * 0.09f, 0.075f), 0.03f, 0.055f, 0.15f, 0.36f, 0.38f, 0.42f);
        }
    }

    // --- 6) BOCAIS: haste + sino flarado (3 aneis de largura crescente pra baixo) e um
    //        anel interno escuro. E' a peca que mais vende "propulsor". ---
    for (float sgn : {-1.0f, 1.0f}) {
        float side = 0.105f * sgn;
        part(P(side, -0.185f, 0.09f), 0.075f, 0.07f, 0.075f, 0.30f, 0.31f, 0.34f);
        const float bw[3] = {0.085f, 0.105f, 0.125f};
        for (int k = 0; k < 3; ++k) {
            part(P(side, -0.225f - (float)k * 0.035f, 0.09f), bw[k], 0.035f, bw[k], 0.24f - (float)k * 0.03f,
                 0.25f - (float)k * 0.03f, 0.28f - (float)k * 0.03f);
        }
        // Garganta: escura quando frio, incandescente quando ligado.
        gfx::Emissive hot(active ? 2.0f : 0.0f);
        part(P(side, -0.30f, 0.09f), 0.075f, 0.022f, 0.075f, active ? 1.0f : 0.10f, active ? 0.62f : 0.10f,
             active ? 0.22f : 0.12f);
    }

    // --- 7) Alcas: 2 tiras passando por cima dos ombros e descendo pro peito. ---
    for (float sgn : {-1.0f, 1.0f}) {
        part(P(0.115f * sgn, 0.145f, -0.06f), 0.05f, 0.05f, 0.20f, 0.42f, 0.44f, 0.48f);
        part(P(0.115f * sgn, 0.02f, -0.24f), 0.045f, 0.28f, 0.05f, 0.42f, 0.44f, 0.48f);
    }

    // --- 8) Medidor de combustivel: barra que ENCURTA conforme o tanque baixa, sobre um
    //        trilho escuro. Le o estado real sem precisar olhar o HUD. ---
    {
        const float rail_w = 0.16f;
        part(P(-0.02f, 0.115f, 0.175f), rail_w, 0.030f, 0.02f, 0.10f, 0.11f, 0.12f);
        float lit = std::max(0.012f, rail_w * fuel);
        // Cresce a partir da ponta esquerda do trilho: centro desloca com o comprimento.
        float cx2 = -0.02f - (rail_w - lit) * 0.5f;
        bool low = fuel < 0.25f;
        gfx::Emissive bright;
        part(P(cx2, 0.115f, 0.185f), lit, 0.022f, 0.02f, low ? 0.95f : 0.25f, low ? 0.45f : 0.90f,
             low ? 0.15f : 0.40f);
    }

    // --- 9) Luz de estado: verde com combustivel, vermelha piscando quando acaba. ---
    {
        bool fuel_ok = g_player.jetpack_fuel > 15.0f;
        float pulse = fuel_ok ? 1.0f : std::max(0.0f, 0.45f + 0.55f * std::sin(g_player.anim_frame * 9.0f));
        gfx::Emissive bright;
        part(P(0.10f, 0.115f, 0.185f), 0.035f, 0.035f, 0.02f,
             (fuel_ok ? 0.20f : 0.95f) * pulse, (fuel_ok ? 0.90f : 0.20f) * pulse, 0.25f * pulse);
    }
}

void Astronaut::draw_pistol() const {
    // Refeita com render_box_oriented_3d: eram 3 CUBOS em fila (cabo, cano, ponta), e cubo
    // alinhado ao eixo do mundo fica torto quando o personagem olha na diagonal - o mesmo
    // problema que a mochila tinha. Com caixa orientada da' pra ter cano fino e comprido,
    // corpo achatado, mira em cima e uma celula de energia atras, tudo girando com o braco.
    // NIVEL DA ARMA (1..3, ver weapon_level em creatures.h): as pecas abaixo mudam com ele.
    // A DISTANCIA DO BOCAL NAO muda em nenhum nivel - o 0.385f do halo esta duplicado em
    // get_weapon_muzzle_pos (player_physics.cpp), que e' a origem do traco do tiro; move-lo
    // exigiria editar os dois lugares e o tiro passaria a sair de um ponto errado se um
    // deles fosse esquecido. Evolucao visual vem de PECAS NOVAS, cor e brilho.
    const int wlv = weapon_level();
    const bool mk2 = wlv >= 2, mk3 = wlv >= 3;
    // Acabamento dourado quando o trilho de legado esta completo (recompensa cosmetica da
    // missao 13 - puramente visual, nenhum efeito mecanico).
    const bool legacy_trim = objectives_legacy_complete();
    auto G = [&](float fwd, float up, float side) { return gun_point(fwd, up, side); };

    // Cabo inclinado pra tras (2 blocos escalonados dao a leitura de empunhadura).
    part(G(0.015f, -0.055f, 0.0f), 0.065f, 0.115f, 0.075f, 0.16f, 0.17f, 0.20f);
    part(G(-0.03f, -0.105f, 0.0f), 0.060f, 0.075f, 0.065f, 0.13f, 0.14f, 0.16f);
    // Guarda-mato sob o cabo.
    part(G(0.075f, -0.075f, 0.0f), 0.045f, 0.035f, 0.10f, 0.20f, 0.21f, 0.24f);

    // Corpo/receptor: achatado e mais largo que alto.
    part(G(0.085f, 0.015f, 0.0f), 0.085f, 0.085f, 0.19f, 0.26f, 0.28f, 0.32f);
    // Placa lateral clara de cada lado (contraste, senao a arma inteira le como um borrao).
    {
        float pr = 0.52f, pg = 0.55f, pb = 0.60f;
        if (mk2) { pr = 0.40f; pg = 0.72f; pb = 0.80f; }   // liga clara azulada
        if (mk3) { pr = 0.62f; pg = 0.88f; pb = 0.96f; }
        if (legacy_trim) { pr = 0.86f; pg = 0.72f; pb = 0.30f; }
        for (float sgn : {-1.0f, 1.0f}) {
            part(G(0.085f, 0.015f, 0.046f * sgn), 0.012f, 0.055f, 0.13f, pr, pg, pb);
        }
    }

    // Celula de energia atras do receptor: barra acesa que ENCURTA conforme o cooldown.
    {
        float charge = 1.0f - clamp01(laser_cooldown_fraction());
        part(G(0.03f, 0.055f, 0.0f), 0.055f, 0.030f, 0.085f, 0.10f, 0.11f, 0.13f);
        gfx::Emissive bright;
        float lit = std::max(0.008f, 0.085f * charge);
        part(G(0.03f - (0.085f - lit) * 0.5f, 0.058f, 0.0f), 0.042f, 0.022f, lit, 0.30f, 0.92f, 1.0f);
    }

    // Mira em cima (base + 2 postes).
    part(G(0.10f, 0.062f, 0.0f), 0.035f, 0.020f, 0.11f, 0.20f, 0.21f, 0.24f);
    part(G(0.055f, 0.088f, 0.0f), 0.030f, 0.038f, 0.020f, 0.34f, 0.36f, 0.40f);
    part(G(0.155f, 0.082f, 0.0f), 0.026f, 0.028f, 0.020f, 0.34f, 0.36f, 0.40f);

    // Cano: fino e COMPRIDO (era um cubo de 0.09), com 2 aneis de refrigeracao.
    part(G(0.245f, 0.020f, 0.0f), 0.050f, 0.050f, 0.17f, 0.22f, 0.24f, 0.27f);
    for (float fw : {0.195f, 0.275f}) {
        part(G(fw, 0.020f, 0.0f), 0.072f, 0.072f, 0.022f, 0.44f, 0.47f, 0.52f);
    }
    // ---- PECAS QUE SO' EXISTEM NOS NIVEIS ALTOS ----
    if (mk2) {
        // Trilho superior sobre o receptor: silhueta mais tecnica sem alongar a arma.
        part(G(0.10f, 0.082f, 0.0f), 0.052f, 0.014f, 0.15f, 0.30f, 0.33f, 0.38f);
    }
    if (mk3) {
        // Segundo par de aneis de arrefecimento (a arma dissipa mais energia agora).
        for (float fw : {0.225f, 0.305f}) {
            part(G(fw, 0.020f, 0.0f), 0.066f, 0.066f, 0.016f, 0.58f, 0.62f, 0.68f);
        }
        // Capacitor sob o cano, com faixa acesa.
        part(G(0.215f, -0.032f, 0.0f), 0.048f, 0.036f, 0.13f, 0.12f, 0.13f, 0.15f);
        gfx::Emissive bright;
        part(G(0.215f, -0.030f, 0.0f), 0.030f, 0.020f, 0.10f, 0.45f, 0.92f, 1.0f);
        // Pulso de energia percorrendo o cano em direcao ao bocal - uma caixinha clara cujo
        // `fwd` anda de 0.17 a 0.33 e reinicia. Usa anim_frame (o mesmo relogio do tip_glow),
        // entao nao precisa de estado novo nem de timer proprio.
        float pulse_t = std::fmod(g_player.anim_frame * 1.6f, 1.0f);
        part(G(0.17f + pulse_t * 0.16f, 0.020f, 0.0f), 0.056f, 0.056f, 0.020f, 0.55f, 0.95f, 1.0f);
    }

    // Emissor: bocal escuro + nucleo pulsante, na PONTA (e' de onde o traco do tiro sai -
    // ver get_weapon_muzzle_pos em player_physics.cpp).
    part(G(0.345f, 0.020f, 0.0f), 0.062f, 0.062f, 0.040f, 0.14f, 0.15f, 0.17f);
    const float tip_glow = pistol_tip_glow();
    // Nucleo maior e mais quente a cada nivel (o Mk III fica quase branco).
    float core_sz = mk3 ? 0.052f : (mk2 ? 0.046f : 0.040f);
    float core_r = mk3 ? 0.85f : (mk2 ? 0.55f : 0.35f);
    gfx::Emissive hot(2.0f);
    part(G(0.372f, 0.020f, 0.0f), core_sz, core_sz, 0.022f, core_r * tip_glow, 0.92f * tip_glow,
         1.0f * tip_glow);
}

// Fogo dos DOIS bocais, nas coordenadas em que a mochila os desenha: saindo de um ponto central, a
// chama nao encostava em bocal nenhum. Na rajada de pouso ela e' maior e mais branca, para o jogador
// ver que esta freando de verdade (pedido dele).
struct Flame {
    bool braking = g_player.landing_assist_active;
    float boost = braking ? 2.0f : 1.0f;
    float flicker = (0.8f + 0.4f * std::sin(g_player.jetpack_flame_anim * 2.0f)) * boost;
    // x0.72: sao duas chamas; com o tamanho cheio viravam uma bola de fogo atras do personagem.
    float size = (0.15f + 0.05f * std::sin(g_player.jetpack_flame_anim * 3.0f)) * boost * 0.72f;
};

void Astronaut::draw_flame() const {
    const Flame f;
    gfx::Emissive hot(2.0f);
    for (float sgn : {-1.0f, 1.0f}) {
        const Vec3 nozzle = pack_point(0.105f * sgn, 0.0f, 0.09f);
        const int layers = f.braking ? 4 : 3;
        for (int i = 0; i < layers; ++i) {
            const float y = py + 0.10f - (float)i * 0.15f;
            const float size = f.size * (1.0f - (float)i * 0.2f);
            const float k = std::min(1.0f, f.flicker * (1.0f - (float)i * 0.18f));
            render_cube_3d(nozzle.x, y, nozzle.z, size * 0.6f, k, (f.braking ? 0.98f : 0.95f) * k, (f.braking ? 0.70f : 0.3f) * k, 0.95f);
            render_cube_3d(nozzle.x, y - 0.08f, nozzle.z, size * 0.8f, k, 0.55f * k, 0.1f * k, 0.85f);
            render_cube_3d(nozzle.x, y - 0.15f, nozzle.z, size, 0.95f * k, 0.25f * k, 0.05f * k, 0.7f);
        }
        // Fagulhas caindo.
        const int sparks = f.braking ? 8 : 4;
        for (int i = 0; i < sparks; ++i) {
            const float sway = std::sin(g_player.jetpack_flame_anim * 5.0f + (float)i * 1.5f) * 0.08f * f.boost;
            const float fall = std::fmod(g_player.jetpack_flame_anim * 0.5f + (float)i * 0.25f, 0.5f);
            const float alpha = 0.8f - fall * 1.5f;
            if (alpha > 0.0f)
                render_cube_3d(nozzle.x + sway, py - 0.1f - fall, nozzle.z + sway * 0.5f, 0.05f * f.boost, 1.0f, 0.6f, 0.1f, alpha);
        }
    }
}

void Astronaut::draw_halos() const {
    if (g_player.jetpack_active) {
        const Flame f;
        const float heat = 0.7f + 0.3f * std::sin(g_player.jetpack_flame_anim * 7.0f);
        for (float sgn : {-1.0f, 1.0f}) {
            const Vec3 nozzle = pack_point(0.105f * sgn, 0.0f, 0.09f);
            render_glow_disc_3d({nozzle.x, py + 0.02f, nozzle.z}, f.size * (f.braking ? 2.2f : 1.6f),
                                1.0f, f.braking ? 0.75f : 0.55f, 0.15f, std::min(1.0f, 0.55f * f.flicker), 10);
            render_glow_disc_3d(pack_point(0.105f * sgn, -0.315f, 0.09f), 0.085f, 1.0f, 0.58f, 0.20f, 0.75f * heat, 8);
        }
    }
    if (g_selected == Block::LaserPistol) {
        // Halo do emissor - o que faz a arma ler como energia e nao como ferro. Cresce com o nivel.
        const int level = weapon_level();
        const bool gold = objectives_legacy_complete();
        const float radius = level >= 3 ? 0.125f : (level >= 2 ? 0.098f : 0.075f);
        const float alpha = level >= 3 ? 0.62f : (level >= 2 ? 0.53f : 0.45f);
        render_glow_disc_3d(gun_point(0.385f, 0.020f, 0.0f), radius, gold ? 0.95f : (level >= 3 ? 0.70f : 0.40f),
                            gold ? 0.82f : 0.92f, gold ? 0.40f : 1.0f, alpha * pistol_tip_glow(), 10);
    }
}

// === ONDA DE CHOQUE DE POUSO (ver g_physics.landing_dust_timer/landing_dust_pos, disparado em
// apply_single_physics_step quando a rajada instantanea liga). Layout pedido pelo jogador: poeira baixa
// e larga, sem nada subindo muito - um anel de fragmentos ACHATADOS (planos, nao cubos) que se expande
// rente ao chao, com o miolo preenchido, e so' um resto discreto de fumaca.
void draw_landing_dust() {
    if (g_physics.landing_dust_timer <= 0.0f) return;
    constexpr float kLandingDustDuration = 1.1f; // deve bater com player_physics.cpp
    float t = 1.0f - clamp01(g_physics.landing_dust_timer / kLandingDustDuration);
    Vec3 base = g_physics.landing_dust_pos;

    // Hash pseudo-aleatorio deterministico (mesmo indice sempre da o mesmo valor -
    // aleatoriedade de verdade piscaria frame a frame).
    auto hash01 = [](int i, float salt) -> float {
        float x = std::sin((float)i * 12.9898f + salt * 78.233f) * 43758.5453f;
        return x - std::floor(x);
    };

    // Escala pelo tamanho da queda (ver g_physics.landing_dust_intensity,
    // calculado em apply_single_physics_step a partir da velocidade de impacto no
    // instante da rajada) - um pulo pequeno da so um respingo, uma queda de
    // verdade da uma onda bem maior. Piso de 0.55 (nao 0, ja que a intensidade
    // crua ja tem piso 0.25) pra um pulo pequeno ainda deixar algo visivel.
    float scale = 0.55f + 0.45f * g_physics.landing_dust_intensity;

    // --- Anel da onda: se expande rapido (kWaveLife curto) e some - o "estouro"
    // do impacto, nao uma nuvem persistente. ---
    const float kWaveLife = 0.45f;
    float wave_t = clamp01(t / kWaveLife);
    if (wave_t < 1.0f) {
        float wave_radius = (0.20f + wave_t * 2.3f) * scale;
        float wave_alpha = (1.0f - wave_t) * 0.90f;
        float wave_y = base.y + 0.02f; // colado no chao
        const int kWaveChunks = 20;
        for (int i = 0; i < kWaveChunks; ++i) {
            float ang = ((float)i / (float)kWaveChunks) * 6.2831853f + hash01(i, 1.0f) * 0.35f;
            float r = wave_radius * (0.85f + hash01(i, 2.0f) * 0.30f);
            float dx = std::cos(ang) * r;
            float dz = std::sin(ang) * r;
            float size = (0.22f + hash01(i, 3.0f) * 0.18f) * (1.0f - wave_t * 0.3f) * scale;
            float shade = 0.74f + hash01(i, 4.0f) * 0.18f;
            render_plane_3d(base.x + dx, wave_y, base.z + dz, size,
                shade, shade * 0.60f, shade * 0.36f, wave_alpha);
        }
    }

    // --- Fumaca branca se espalhando JUNTO com a onda (nao so subindo parada no
    // lugar) - mesma ideia da onda de poeira, um pouco mais alta/mais lenta pra
    // durar um tico mais e ler como fumaca por cima da poeira, nao afogada nela. ---
    const float kSmokeWaveLife = kWaveLife * 1.7f;
    float smoke_wave_t = clamp01(t / kSmokeWaveLife);
    if (smoke_wave_t < 1.0f) {
        float smoke_wave_radius = (0.15f + smoke_wave_t * 1.9f) * scale;
        float smoke_wave_alpha = (1.0f - smoke_wave_t) * 0.55f;
        const int kSmokeWaveChunks = 16;
        for (int i = 0; i < kSmokeWaveChunks; ++i) {
            float ang = ((float)i / (float)kSmokeWaveChunks) * 6.2831853f + hash01(i, 30.0f) * 0.4f;
            float r = smoke_wave_radius * (0.7f + hash01(i, 31.0f) * 0.45f);
            float dx = std::cos(ang) * r;
            float dz = std::sin(ang) * r;
            float smoke_wave_y = base.y + 0.06f + smoke_wave_t * 0.30f; // sobe um pouco enquanto se espalha
            float size = (0.24f + hash01(i, 32.0f) * 0.18f) * (0.7f + smoke_wave_t * 0.5f) * scale;
            float shade = 0.92f + hash01(i, 33.0f) * 0.08f;
            render_cube_3d(base.x + dx, smoke_wave_y, base.z + dz, size,
                shade, shade, shade, smoke_wave_alpha, false);
        }
    }

    // --- Miolo: poeira baixa preenchendo o centro por um pouco mais de tempo, pra
    // nao sobrar um buraco vazio dentro do anel enquanto ele se expande/some. ---
    float core_t = clamp01(t / 0.75f);
    float core_alpha = (1.0f - core_t) * 0.55f;
    const int kCorePuffs = 12;
    for (int i = 0; i < kCorePuffs; ++i) {
        float ang = hash01(i, 5.0f) * 6.2831853f;
        float r = hash01(i, 6.0f) * (0.25f + core_t * 1.0f) * scale;
        float dx = std::cos(ang) * r;
        float dz = std::sin(ang) * r;
        float size = (0.20f + hash01(i, 7.0f) * 0.14f) * scale;
        float shade = 0.70f + hash01(i, 8.0f) * 0.16f;
        render_plane_3d(base.x + dx, base.y + 0.015f, base.z + dz, size,
            shade, shade * 0.58f, shade * 0.34f, core_alpha);
    }

    // --- Fumaca: poucos fios discretos subindo pouco - resto secundario, nao o
    // foco (o foco e a onda no chao). ---
    const int kSmokeWisps = 4;
    for (int i = 0; i < kSmokeWisps; ++i) {
        float phase = hash01(i, 20.0f) * 0.3f;
        float local_t = clamp01((t - phase) / (1.0f - phase));
        if (local_t <= 0.0f) continue;
        float ang = hash01(i, 21.0f) * 6.2831853f;
        float r = (0.15f + local_t * 0.40f) * scale;
        float dx = std::cos(ang) * r;
        float dz = std::sin(ang) * r;
        float smoke_y = base.y + 0.15f + local_t * 0.55f; // sobe pouco de proposito
        float smoke_size = (0.14f + local_t * 0.16f) * scale;
        float smoke_shade = 0.92f + hash01(i, 22.0f) * 0.08f;
        float smoke_alpha = (1.0f - local_t) * (1.0f - local_t) * 0.55f;
        render_cube_3d(base.x + dx, smoke_y, base.z + dz,
            smoke_size, smoke_shade, smoke_shade, smoke_shade, smoke_alpha, false);
    }
}

}  // namespace

void player_draw(gfx::Pass pass) {
    const Astronaut a(pass == gfx::Pass::Shadow);
    // Textura branca antes do corpo: as pecas nao mandam UV, e com o atlas ligado o personagem sairia
    // multiplicado por um texel qualquer dele (era o "de noite o boneco fica escuro").
    rlSetTexture(rlGetTextureIdDefault());
    if (pass != gfx::Pass::Transparent) {
        if (!gfx::visible({a.px, a.py + 0.4f, a.pz}, 1.2f)) return;
        a.draw_suit();
        a.draw_jetpack();
        if (g_selected == Block::LaserPistol) a.draw_pistol();
        return;
    }

    // Circulo de perigo no chao quando a vida ou o oxigenio estao baixos.
    if (g_player.hp < 30 || g_player_oxygen < 20.0f) {
        const float pulse = 0.5f + 0.5f * std::sin(g_player.anim_frame * 8.0f);
        gfx::Emissive bright;
        render_plane_3d(a.px, g_player.ground_height + 0.03f, a.pz, 1.2f, 0.95f, 0.35f, 0.20f, pulse * 0.3f);
    }
    draw_landing_dust();
    // jetpack_active sozinho e' a condicao certa: a rajada de pouso automatica o liga mesmo sem
    // combustivel, e e' ali que o jogador mais espera ver a chama.
    if (g_player.jetpack_active) a.draw_flame();
    gfx::begin_glow();
    a.draw_halos();
    gfx::end_glow();
}
