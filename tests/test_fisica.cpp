// Fisica do jogador, exercitada pela mesma funcao que o jogo chama (step_player_physics).
//
// Eixos: Player::pos guarda (x, z) nos campos (x, y); a altitude e' pos_y. O centro do tile (x, z)
// fica na propria coordenada inteira.
//
// "Relato" no comentario marca defeito que o dono do jogo reportou e que ja foi corrigido. A historia
// de cada um esta em src/player_physics.cpp; o teste daqui impede que ele volte.

#include "test_framework.h"

#include "config_types.h"
#include "player_physics.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <random>

extern PhysicsConfig g_physics_cfg;
extern int g_base_x, g_base_y;

namespace {

constexpr int kSize = 128;            // fica longe do distrito de interiores, unico lugar com teto
constexpr int kMid = kSize / 2;
constexpr int kFloorUnits = 40;       // altura do chao em unidades de heightmap
constexpr float kFloor = kFloorUnits * kHeightScale;
constexpr float kFrame = 1.0f / 60.0f;

// ---------------------------------------------------------------- entrada do jogador

struct Controls {
    Vec2 move = {0.0f, 0.0f};
    bool run = false;
    bool jump = false;
};

// Mesma montagem de update_game(): apertar e soltar o pulo sao bordas entre dois quadros.
void step(const Controls& controls, float frame = kFrame) {
    PlayerPhysicsInput input;
    input.move = controls.move;
    input.has_move = controls.move.x != 0.0f || controls.move.y != 0.0f;
    input.run = controls.run;
    input.jump_held = controls.jump;
    input.jump_pressed = controls.jump && !g_physics.jump_was_held;
    input.jump_released = !controls.jump && g_physics.jump_was_held;
    g_physics.jump_was_held = controls.jump;
    step_player_physics(input, frame);
}

// Repete os controles por `seconds` ou ate `done()`. Devolve se `done()` aconteceu.
template <class Condition>
bool play_until(float seconds, const Controls& controls, Condition done) {
    const int frames = (int)std::lround(seconds / kFrame);
    for (int i = 0; i < frames; ++i) {
        step(controls);
        if (done()) return true;
    }
    return false;
}

void play(float seconds, const Controls& controls) {
    play_until(seconds, controls, [] { return false; });
}

const Controls kIdle{};
const Controls kHoldJump{{0.0f, 0.0f}, false, true};

bool standing() { return g_player.on_ground; }
bool landing_assist() { return g_physics.landing_assist_engaged; }

// ---------------------------------------------------------------- mundos de teste

void fill(int x0, int z0, int x1, int z1, Block ground, int height_units) {
    for (int z = std::min(z0, z1); z <= std::max(z0, z1); ++z) {
        for (int x = std::min(x0, x1); x <= std::max(x0, x1); ++x) {
            g_world->set_ground(x, z, ground);
            g_world->set_height(x, z, (int16_t)height_units);
        }
    }
}

void place_player(float altitude) {
    g_player = Player{};
    g_physics = PhysicsRuntime{};
    g_player.pos = {(float)kMid, (float)kMid};
    g_player.pos_y = altitude;
    g_player.on_ground = altitude <= kFloor;
    reset_player_physics_runtime(true);
}

// Planicie com o jogador no meio, `lift` unidades acima do chao.
void make_plain(Block ground = Block::Dirt, float lift = 0.0f) {
    delete g_world;
    g_world = new World(kSize, kSize, 1, false);
    fill(0, 0, kSize - 1, kSize - 1, ground, kFloorUnits);
    place_player(kFloor + lift);
}

// Lago quadrado de `half` tiles para cada lado, com margem `bank_units` acima da superficie. O jogador
// comeca no meio, `depth` abaixo da superficie.
void make_lake(int half, float depth, int bank_units = 0) {
    make_plain();
    fill(0, 0, kSize - 1, kSize - 1, Block::Dirt, kFloorUnits + bank_units);
    fill(kMid - half, kMid - half, kMid + half, kMid + half, Block::Water, kFloorUnits);
    g_world->sea_level = kFloorUnits;
    place_player(kFloor - depth);
}

// Uma mesma planta virada e espelhada. A colisao resolve X e Z em separado, entao um defeito costuma
// aparecer so' em algumas das oito orientacoes.
struct Orientation {
    int forward_x, forward_z;
    int side_x, side_z;

    Vec2 direction(float forward, float side) const {
        return vec2_normalize({forward * forward_x + side * side_x, forward * forward_z + side * side_z});
    }
    void fill_area(int forward0, int forward1, int side0, int side1, Block ground, int height_units) const {
        fill(kMid + forward0 * forward_x + side0 * side_x, kMid + forward0 * forward_z + side0 * side_z,
             kMid + forward1 * forward_x + side1 * side_x, kMid + forward1 * forward_z + side1 * side_z,
             ground, height_units);
    }
    template <class Action>
    void for_each_across(int forward, int side0, int side1, Action action) const {
        for (int side = side0; side <= side1; ++side) {
            action(kMid + forward * forward_x + side * side_x, kMid + forward * forward_z + side * side_z);
        }
    }
    float advance() const {
        return (g_player.pos.x - kMid) * forward_x + (g_player.pos.y - kMid) * forward_z;
    }
    float drift() const {
        return (g_player.pos.x - kMid) * side_x + (g_player.pos.y - kMid) * side_z;
    }
};

std::ostream& operator<<(std::ostream& out, const Orientation& o) {
    return out << "frente (" << o.forward_x << "," << o.forward_z << ") lado (" << o.side_x << "," << o.side_z << ")";
}

const Orientation kOrientations[] = {
    {1, 0, 0, 1}, {1, 0, 0, -1}, {-1, 0, 0, 1}, {-1, 0, 0, -1},
    {0, 1, 1, 0}, {0, 1, -1, 0}, {0, -1, 1, 0}, {0, -1, -1, 0},
};

constexpr int kFar = 40;   // "ate o fim da area util", para paredes e plataformas largas

}  // namespace

// ==================================================================== parado, andando, caindo

TEST(fisica, parado_nao_se_move_nem_afunda) {
    make_plain();
    play(10.0f, kIdle);
    CHECK_NEAR(g_player.pos.x, kMid, 1e-4f);
    CHECK_NEAR(g_player.pos.y, kMid, 1e-4f);
    CHECK_NEAR(g_player.pos_y, kFloor, 1e-3f);
    CHECK(g_player.on_ground);
    CHECK_EQ(g_player.hp, 100);
}

TEST(fisica, andar_e_correr_na_velocidade_da_configuracao) {
    for (const Orientation& o : kOrientations) {
        for (bool run : {false, true}) {
            CASE(o << (run ? " correndo" : " andando"));
            make_plain();
            const Controls forward{o.direction(1, 0), run};
            const float expected = g_physics_cfg.max_speed * (run ? g_physics_cfg.run_multiplier : 1.0f);

            play(1.0f, forward);
            CHECK_NEAR(vec2_length(g_player.vel), expected, 0.01f);

            const float start = o.advance();
            play(1.0f, forward);
            CHECK_NEAR(o.advance() - start, expected, 0.05f);
            CHECK_NEAR(o.drift(), 0.0f, 1e-3f);
            CHECK_NEAR(g_player.pos_y, kFloor, 1e-3f);
        }
    }
}

TEST(fisica, soltar_o_comando_faz_parar) {
    make_plain();
    play(1.0f, {{1.0f, 0.0f}});
    play(0.5f, kIdle);
    CHECK_NEAR(vec2_length(g_player.vel), 0.0f, 1e-4f);
}

// Relato: areia, agua e lama congelavam o jogador, porque o atrito vencia o proprio andar.
TEST(fisica, nenhum_terreno_congela_quem_anda) {
    const struct { Block ground; const char* name; float speed_mult; } grounds[] = {
        {Block::Dirt, "terra", 1.0f},
        {Block::Snow, "neve", 1.0f},
        {Block::Stone, "pedra", g_physics_cfg.terrain_stone_speed},
        {Block::Ice, "gelo", g_physics_cfg.terrain_ice_speed},
        {Block::Sand, "areia", g_physics_cfg.terrain_sand_speed},
        {Block::Organic, "lama", g_physics_cfg.terrain_mud_speed},
    };
    for (const auto& terrain : grounds) {
        CASE(terrain.name);
        make_plain(terrain.ground);
        play(2.0f, {{1.0f, 0.0f}});
        const float expected = g_physics_cfg.max_speed * terrain.speed_mult;
        CHECK_NEAR(vec2_length(g_player.vel), expected, 0.05f);
        CHECK_GE(g_player.pos.x - kMid, 2.0f * expected * 0.8f);   // o resto e' a arrancada
    }
}

TEST(fisica, percurso_nao_depende_da_taxa_de_quadros) {
    make_plain();
    play(3.0f, {{1.0f, 0.0f}});
    const float reference = g_player.pos.x - kMid;
    for (int fps : {30, 144, 240}) {
        CASE(fps << " quadros por segundo");
        make_plain();
        for (int i = 0; i < 3 * fps; ++i) step({{1.0f, 0.0f}}, 1.0f / (float)fps);
        CHECK_NEAR(g_player.pos.x - kMid, reference, 0.1f);
    }
}

TEST(fisica, pular_e_voltar_ao_chao) {
    make_plain();
    step(kHoldJump);   // so' um toque: segurar acionaria a mochila no ar
    float highest = g_player.pos_y;
    CHECK(play_until(2.0f, kIdle, [&] {
        highest = std::max(highest, g_player.pos_y);
        return standing();
    }));
    const float apex = g_physics_cfg.jump_velocity * g_physics_cfg.jump_velocity / (2.0f * g_physics_cfg.gravity);
    CHECK_LE(highest - kFloor, apex + 0.05f);
    CHECK_GE(highest - kFloor, apex * 0.7f);   // soltar o botao corta um pouco da subida
    CHECK_NEAR(g_player.pos_y, kFloor, 1e-3f);
    CHECK_EQ(g_player.hp, 100);
}

TEST(fisica, cair_e_pousar_sem_afundar_nem_se_ferir) {
    for (float height : {0.5f, 2.0f, 6.0f, 15.0f, 40.0f}) {
        CASE("queda de " << height);
        make_plain(Block::Dirt, height);
        CHECK(play_until(10.0f, kIdle, standing));
        play(0.5f, kIdle);
        CHECK_NEAR(g_player.pos_y, kFloor, 1e-3f);
        CHECK_EQ(g_player.hp, 100);
    }
}

// ==================================================================== mochila a jato e pouso

// Pedido do dono: queda livre de verdade e uma rajada unica "a poucos metros do chao".
TEST(fisica, assistencia_de_pouso_so_dispara_perto_do_chao) {
    make_plain(Block::Dirt, 40.0f);
    float fastest_fall = 0.0f;
    REQUIRE(play_until(10.0f, kIdle, [&] {
        fastest_fall = std::max(fastest_fall, -g_player.vel_y);
        return landing_assist();
    }));
    CHECK_GE(fastest_fall, 30.0f);   // caiu livre ate ali
    CHECK_LE(g_player.pos_y - kFloor, g_physics_cfg.landing_assist_trigger_height);
    CHECK_GE(g_player.pos_y - kFloor, g_physics_cfg.landing_assist_trigger_height - 1.0f);
    CHECK_LE(-g_player.vel_y, g_physics_cfg.fall_damage_min_speed);

    CHECK(play_until(2.0f, kIdle, standing));
    step(kIdle);
    CHECK(!landing_assist());
    CHECK_EQ(g_player.hp, 100);
}

// Relato: "propulsao infinita apertando shift com espaco rapido". A assistencia ficava engatada com a
// gravidade desligada: passando da beirada de um plato nesse instante, o jogador subia para sempre.
TEST(fisica, espaco_durante_a_assistencia_nao_vira_voo_infinito) {
    const Controls run_forward{{1.0f, 0.0f}, true};
    make_plain(Block::Dirt, 30.0f);
    REQUIRE(play_until(10.0f, run_forward, landing_assist));
    const int edge = world_to_tile(g_player.pos.x) + 1;

    for (int period : {0, 1, 3, 10}) {
        CASE("espaco alternado a cada " << period << " quadros (0 = segurado)");
        make_plain(Block::Dirt, 30.0f);
        fill(edge, 0, kSize - 1, kSize - 1, Block::Dirt, 0);
        REQUIRE(play_until(10.0f, run_forward, landing_assist));
        bool landed = false;
        for (int frame = 0; frame < 40 * 60 && !landed; ++frame) {
            step({{1.0f, 0.0f}, true, period == 0 || (frame / period) % 2 == 0});
            landed = standing();
        }
        CHECK(landed);
    }
}

TEST(fisica, mochila_sobe_gastando_combustivel_e_o_tanque_acaba) {
    make_plain();
    play(2.0f, kHoldJump);
    CHECK_GE(g_player.pos_y - kFloor, 3.0f);
    CHECK_LE(g_player.jetpack_fuel, 100.0f - 1.5f * g_physics_cfg.jetpack_fuel_consume);
    CHECK(play_until(40.0f, kHoldJump, standing));   // nem segurando para sempre
}

TEST(fisica, mochila_recarrega_no_chao) {
    make_plain();
    g_player.jetpack_fuel = 20.0f;
    play(2.0f, kIdle);
    CHECK_NEAR(g_player.jetpack_fuel, 20.0f + 2.0f * g_physics_cfg.jetpack_fuel_regen, 1.0f);
}

// ==================================================================== agua

// Relato: "nao to conseguindo andar na agua". Cada coluna de agua contava como parede solida.
TEST(fisica, nadar_para_frente_com_velocidade_util) {
    const float swim_speed = g_physics_cfg.max_speed * g_physics_cfg.terrain_water_speed;
    for (float depth : {0.0f, 0.05f, 0.3f, 0.6f, 1.0f, 1.8f}) {
        CASE("profundidade " << depth);
        make_lake(kFar, depth);
        play(2.0f, {{1.0f, 0.0f}});
        CHECK(g_physics.in_water);
        CHECK_GE(g_player.pos.x - kMid, 1.6f * swim_speed);   // 2 s menos a arrancada
        if (depth <= 0.5f) {                                  // quem nada raso flutua
            CHECK_GE(g_player.pos_y, kFloor - depth - 0.01f);
            CHECK_LE(g_player.pos_y, kFloor + 0.01f);
        } else {
            CHECK_NEAR(g_player.pos_y, kFloor - depth, 0.01f);   // sem ser jogado para a superficie
        }
    }
}

// Relato: "cai na agua e nao consigo sair". No lago pequeno a margem esta ao alcance da sondagem de 10
// tiles; no grande nao.
TEST(fisica, sai_da_agua_em_qualquer_margem) {
    for (int half : {3, 25}) {
        for (int bank_units : {0, 2, 4, 8, 12, 20, 32}) {
            for (float fuel : {100.0f, 0.0f}) {
                for (const Orientation& o : kOrientations) {
                    for (float side : {0.0f, 1.0f}) {
                        CASE("lago de " << half * 2 + 1 << ", margem " << bank_units * kHeightScale
                             << ", tanque " << fuel << ", " << o << (side > 0.0f ? " na diagonal" : ""));
                        const float bank = kFloor + bank_units * kHeightScale;
                        make_lake(half, 0.5f, bank_units);
                        g_player.jetpack_fuel = fuel;

                        const Vec2 toward_bank = o.direction(1.0f, side);
                        CHECK(play_until(60.0f, {toward_bank, false, true}, [&] {
                            const bool dry = std::fabs(g_player.pos.x - kMid) > half + 1.0f ||
                                             std::fabs(g_player.pos.y - kMid) > half + 1.0f;
                            return dry && g_player.pos_y >= bank - 0.05f;
                        }));
                        play(4.0f, kIdle);
                        CHECK(standing());
                        CHECK(!g_physics.in_water);
                        CHECK_NEAR(g_player.pos_y, bank, 0.01f);
                    }
                }
            }
        }
    }
}

// Relato: uma praia, mesmo baixa, virava parede invisivel para quem chegava nadando.
TEST(fisica, sai_da_agua_so_andando_quando_a_margem_e_baixa) {
    const int limit = (int)std::lround(g_physics_cfg.step_height / kHeightScale);
    for (const Orientation& o : kOrientations) {
        for (int bank_units = 0; bank_units <= limit; ++bank_units) {
            CASE("margem " << bank_units * kHeightScale << ", " << o);
            make_lake(3, 0.0f, bank_units);
            play(6.0f, {o.direction(1, 0)});
            CHECK(standing());
            CHECK(!g_physics.in_water);
            CHECK_NEAR(g_player.pos_y, kFloor + bank_units * kHeightScale, 0.01f);
        }
    }
}

// Relato: "buguei dentro da agua, nao consigo sair". Longe da margem so' a mochila tira dali.
TEST(fisica, decola_do_meio_de_um_lago_grande) {
    for (float depth : {0.0f, 1.0f, 3.0f}) {
        CASE("profundidade " << depth);
        make_lake(kFar, depth);
        play(3.0f, kHoldJump);
        CHECK(!g_physics.in_water);
        CHECK_GE(g_player.pos_y, kFloor + 2.0f);
    }
}

// Relato: "quando tento voar sobre a agua ele do nada aparece dentro dela".
TEST(fisica, voar_sobre_a_agua_nao_puxa_para_dentro) {
    make_lake(kFar, -8.0f);
    const float biggest_drop = g_physics_cfg.terminal_velocity * kFrame + 0.01f;
    float previous = g_player.pos_y;
    for (int frame = 0; frame < 3 * 60; ++frame) {
        step({{1.0f, 0.0f}, false, true});
        REQUIRE(std::fabs(g_player.pos_y - previous) <= biggest_drop);
        REQUIRE(g_player.pos_y <= kFloor + 1.0f || !g_physics.in_water);
        previous = g_player.pos_y;
    }
}

// Relato: "a mochila nao ta se recuperando". Dentro da agua a recarga nunca acontecia.
TEST(fisica, mochila_recarrega_dentro_da_agua) {
    for (float depth : {0.0f, 1.0f}) {
        CASE("profundidade " << depth);
        make_lake(kFar, depth);
        g_player.jetpack_fuel = 20.0f;
        play(3.0f, kIdle);
        CHECK(g_physics.in_water);
        CHECK_NEAR(g_player.jetpack_fuel, 20.0f + 3.0f * 0.5f * g_physics_cfg.jetpack_fuel_regen, 1.0f);
        CHECK_NEAR(g_player.pos_y, kFloor - depth, 0.01f);   // flutua: nem afunda nem sobe
    }
}

// ==================================================================== degraus

TEST(fisica, sobe_degrau_ate_o_limite_e_para_no_mais_alto) {
    const int limit = (int)std::lround(g_physics_cfg.step_height / kHeightScale);
    for (const Orientation& o : kOrientations) {
        for (int units = 1; units <= limit + 4; ++units) {
            CASE("degrau de " << units * kHeightScale << ", " << o);
            make_plain();
            o.fill_area(4, kFar, -kFar, kFar, Block::Dirt, kFloorUnits + units);
            play(2.5f, {o.direction(1, 0)});
            if (units <= limit) {
                CHECK_NEAR(g_player.pos_y, kFloor + units * kHeightScale, 0.01f);
                CHECK_GE(o.advance(), 8.0f);
            } else {
                CHECK_NEAR(g_player.pos_y, kFloor, 0.01f);
                CHECK_LE(o.advance(), 3.5f);
            }
        }
    }
}

// Relato: "fica parado contra a borda". Andando na diagonal rente a uma parede, o canto do bloco era
// lido como parede inteira.
TEST(fisica, sobe_degrau_em_canto_e_em_corredor_na_diagonal) {
    const int wall = kFloorUnits + 120;
    for (const Orientation& o : kOrientations) {
        for (bool corridor : {false, true}) {
            CASE((corridor ? "corredor de um tile, " : "canto interno, ") << o);
            make_plain();
            o.fill_area(4, kFar, -kFar, kFar, Block::Dirt, kFloorUnits + 4);
            o.fill_area(-kFar, kFar, 1, kFar, Block::Dirt, wall);
            if (corridor) o.fill_area(-kFar, kFar, -kFar, -1, Block::Dirt, wall);
            play(2.5f, {o.direction(1, 1)});
            CHECK_NEAR(g_player.pos_y, kFloor + 1.0f, 0.01f);
            CHECK_GE(o.advance(), 7.0f);
        }
    }
}

TEST(fisica, sobe_escadaria_natural) {
    for (const Orientation& o : kOrientations) {
        CASE(o);
        make_plain();
        for (int i = 1; i <= 16; ++i) o.fill_area(i, i, -kFar, kFar, Block::Dirt, kFloorUnits + 2 * i);
        o.fill_area(17, kFar, -kFar, kFar, Block::Dirt, kFloorUnits + 32);
        play(6.0f, {o.direction(1, 0)});
        CHECK_NEAR(g_player.pos_y, kFloor + 32 * kHeightScale, 0.01f);
    }
}

// Relato: "microquedas constantes em terreno irregular". Cada unidade de descida virava uma queda.
TEST(fisica, descer_degraus_pequenos_nao_vira_queda) {
    for (const Orientation& o : kOrientations) {
        for (int units : {1, 2}) {
            CASE("descida de " << units * kHeightScale << " por tile, " << o);
            make_plain();
            for (int i = 1; i <= 16; ++i) o.fill_area(i, i, -kFar, kFar, Block::Dirt, kFloorUnits - units * i);
            o.fill_area(17, kFar, -kFar, kFar, Block::Dirt, kFloorUnits - units * 16);
            for (int frame = 0; frame < 5 * 60; ++frame) {
                step({o.direction(1, 0)});
                REQUIRE(g_player.on_ground);
            }
            CHECK_NEAR(g_player.pos_y, kFloor - units * 16 * kHeightScale, 0.01f);
        }
    }
}

// Regra do jogo: so' relevo natural e' escalado andando. Minerio e construcao exigem pulo.
TEST(fisica, minerio_e_construcao_bloqueiam_quem_anda) {
    for (const Orientation& o : kOrientations) {
        for (bool ore : {true, false}) {
            CASE((ore ? "minerio, " : "bloco empilhado, ") << o);
            make_plain();
            o.for_each_across(4, -kFar, kFar, [&](int x, int z) {
                if (ore) g_world->set(x, z, Block::Iron);
                else g_world->stack_push(x, z, Block::Stone);
            });
            play(2.5f, {o.direction(1, 0)});
            CHECK_NEAR(g_player.pos_y, kFloor, 0.01f);
            CHECK_LE(o.advance(), 3.5f);
        }
    }
}

// ==================================================================== robustez

// Terreno sorteado (agua, objetos, pilhas, abismos) e comandos sorteados, com quadros de duracao
// irregular: nada pode virar NaN, sair do mundo ou atravessar o chao.
TEST(fisica, nenhum_valor_invalido_em_terreno_e_comandos_sorteados) {
    make_plain();
    std::mt19937 random(12345);
    auto pick = [&](int count) { return (int)(random() % (unsigned)count); };
    const Block grounds[] = {Block::Dirt, Block::Sand, Block::Ice, Block::Stone, Block::Organic, Block::Water};
    for (int patch = 0; patch < 400; ++patch) {
        const int x = pick(kSize), z = pick(kSize);
        fill(x, z, std::min(x + pick(12), kSize - 1), std::min(z + pick(12), kSize - 1),
             grounds[pick(6)], pick(120));
    }
    for (int i = 0; i < 600; ++i) {
        const int x = pick(kSize), z = pick(kSize);
        if (pick(2)) g_world->set(x, z, Block::Iron);
        else g_world->stack_push(x, z, Block::Stone);
    }
    g_world->sea_level = 30;
    g_base_x = g_base_y = kMid;   // destino do respawn, se morrer de queda

    Controls controls;
    for (int frame = 0; frame < 5 * 60 * 60; ++frame) {
        if (frame % 20 == 0) {
            controls.move = {(float)(pick(3) - 1), (float)(pick(3) - 1)};
            controls.run = pick(2) == 0;
            controls.jump = pick(3) == 0;
        }
        const float frame_times[] = {0.0f, 1.0f / 240.0f, kFrame, kFrame, kFrame, 1.0f / 25.0f, 0.5f};
        step(controls, frame_times[pick(7)]);

        const float values[] = {
            g_player.pos.x, g_player.pos.y, g_player.pos_y, g_player.vel.x, g_player.vel.y, g_player.vel_y,
            g_player.rotation, g_player.jetpack_fuel, g_physics.render_pos.x, g_physics.render_pos.y,
            g_physics.render_pos_y, g_physics.render_rotation,
        };
        for (float value : values) REQUIRE(std::isfinite(value));
        REQUIRE(g_player.pos.x >= 0.0f && g_player.pos.x < (float)kSize);
        REQUIRE(g_player.pos.y >= 0.0f && g_player.pos.y < (float)kSize);
        REQUIRE(g_player.pos_y >= 0.0f && g_player.pos_y < 400.0f);
        REQUIRE(g_player.jetpack_fuel >= 0.0f && g_player.jetpack_fuel <= 100.0f);
        REQUIRE(g_player.hp >= 0 && g_player.hp <= 100);
    }
}

// O passo fixo e' de 120 Hz. Acima disso ha quadros sem passo nenhum, e o aperto que cai num deles
// some: jump_was_held ja virou verdadeiro quando o proximo passo roda.
KNOWN_FAILURE(fisica, pulo_nao_se_perde_acima_de_120_quadros,
              "acima de 120 quadros por segundo o aperto do pulo se perde quando cai num quadro sem passo de fisica") {
    const float frame = 1.0f / 240.0f;
    for (int wait = 0; wait < 4; ++wait) {
        CASE("aperto no quadro " << wait);
        make_plain();
        for (int i = 0; i < 60 + wait; ++i) step(kIdle, frame);
        for (int i = 0; i < 6; ++i) step(kHoldJump, frame);
        CHECK_GE(g_player.pos_y, kFloor + 0.05f);
    }
}
