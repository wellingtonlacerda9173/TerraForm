// Fisica do jogador, exercitada pela mesma funcao que o jogo chama (step_player_physics).
//
// Eixos: Player::pos guarda (x, z) nos campos (x, y); a altitude e' pos_y. O centro do tile (x, z)
// fica na propria coordenada inteira.
//
// "Relato" no comentario marca defeito que o dono do jogo reportou e que ja foi corrigido. A historia
// de cada um esta em src/player_physics.cpp; o teste daqui impede que ele volte.

#include "test_framework.h"

#include "config_io.h"
#include "config_types.h"
#include "creatures.h"
#include "interiors.h"
#include "meteor_crater.h"
#include "modules_building.h"
#include "player_physics.h"
#include "terrain_surface.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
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
    bool down = false;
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
    input.descend_held = controls.down;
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
bool landing_assist() { return g_physics.flight.braking; }
float climb_rate() { return g_player.vel_y; }
float pace_of(const Vec2& v) { return vec2_length(v); }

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

float soil(Vec2 at) { return terrain_surface_y(*g_world, at.x, at.y); }

Vec2 compass(int direction, int directions) {
    const float angle = 2.0f * kPi * (float)direction / (float)directions;
    return {std::cos(angle), std::sin(angle)};
}

// Encosta reta que sobe `degrees` graus na direcao `uphill`, com o jogador na metade dela.
void make_slope(float degrees, Vec2 uphill, int middle_units = 1000) {
    make_plain();
    const float units_per_meter = std::tan(degrees * kPi / 180.0f) / kHeightScale;
    for (int z = 0; z < kSize; ++z) {
        for (int x = 0; x < kSize; ++x) {
            const float along = (float)(x - kMid) * uphill.x + (float)(z - kMid) * uphill.y;
            g_world->set_height(x, z, (int16_t)(middle_units + std::lround(along * units_per_meter)));
        }
    }
    place_player(soil({(float)kMid, (float)kMid}));
}

// Chao ondulado com o serrilhado de uma ou duas unidades que o gerador deixa.
void make_rough_ground(unsigned seed) {
    make_plain();
    std::mt19937 random(seed);
    for (int z = 0; z < kSize; ++z) {
        for (int x = 0; x < kSize; ++x) {
            const float hills = 6.0f * std::sin(x * 0.17f) * std::cos(z * 0.13f);
            g_world->set_height(x, z, (int16_t)(kFloorUnits + std::lround(hills) + (int)(random() % 3) - 1));
        }
    }
    place_player(soil({(float)kMid, (float)kMid}));
}

// Quanto o topo do bloco mais alto que o corpo atravessa passa do pe. Encostar na face nao conta.
float depth_inside_block() {
    constexpr float kTouch = 0.02f;
    float deepest = 0.0f;
    const float half = g_player.w * 0.5f - kTouch;
    for (float dz : {-half, half}) {
        for (float dx : {-half, half}) {
            const int tx = world_to_tile(g_player.pos.x + dx), tz = world_to_tile(g_player.pos.y + dz);
            const float above_soil = get_block_height(object_block_at(*g_world, tx, tz)) + (float)g_world->stack_height_at(tx, tz);
            if (above_soil <= 0.0f) continue;
            deepest = std::max(deepest, terrain_grid_y(*g_world, 2 * tx, 2 * tz) + above_soil - g_player.pos_y);
        }
    }
    return deepest;
}

constexpr float kStepOver = 0.09f;   // topo que passa por baixo do pe sem segurar o jogador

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

// Pedido do dono: queda livre de verdade e o propulsor so' perto do chao, "bem forte". Ele freia em uns 0,35 s, sem
// trocar a velocidade de um quadro para o outro.
TEST(fisica, freio_de_pouso_perto_do_chao_forte_mas_continuo) {
    for (const float height : {12.0f, 25.0f, 40.0f}) {
        CASE("queda de " << height);
        make_plain(Block::Dirt, height);
        float fastest_fall = 0.0f;
        REQUIRE(play_until(10.0f, kIdle, [&] {
            fastest_fall = std::max(fastest_fall, -g_player.vel_y);
            return landing_assist();
        }));
        CHECK_GE(fastest_fall, std::min(36.0f, 0.68f*std::sqrt(2.0f*49.2f*height)));     // caiu livre ate ali
        CHECK_LE(g_player.pos_y - kFloor, 9.0f);

        float seconds = 0.0f, last = -g_player.vel_y, touchdown = last, hardest = 0.0f;
        while (!standing() && seconds < 2.0f) {
            touchdown = -g_player.vel_y;
            step(kIdle);
            seconds += kFrame;
            if (!standing()) hardest = std::max(hardest, last + g_player.vel_y);
            last = -g_player.vel_y;
        }
        CHECK_GE(seconds, 0.25f);
        CHECK_LE(seconds, 0.55f);
        CHECK_LE(touchdown, 9.0f);
        CHECK_LE(hardest, 2.6f);     // m/s por quadro: nenhum corte
        step(kIdle);
        CHECK(!landing_assist());
        CHECK_EQ(g_player.hp, 100);
    }
}

// Sem combustivel o freio so' tira metade da velocidade: degrau e queda media nao ferem, queda alta machuca sem matar.
TEST(fisica, queda_alta_com_o_tanque_vazio_machuca) {
    const auto fall = [](float height) {
        make_plain(Block::Dirt, height);
        g_player.jetpack_fuel = 0.0f;
        REQUIRE(play_until(10.0f, kIdle, standing));
        return 100 - g_player.hp;
    };
    CHECK_EQ(fall(5.0f), 0);
    const int hurt = fall(40.0f);
    CHECK_GE(hurt, 10);
    CHECK_LE(hurt, 30);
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

// ---- O voo tem peso: nada muda de um quadro para o outro ----

namespace {
// Ja' voando a `altitude`, parado no ar.
void lift_off(float altitude) {
    make_plain(Block::Dirt, altitude);
    play(0.5f, kHoldJump);
}
const Controls kFlyAhead{{1.0f, 0.0f}, true, true};
const Controls kDriftAhead{{1.0f, 0.0f}, true, false};
}  // namespace

TEST(fisica, empuxo_cresce_aos_poucos_e_perde_forca_perto_do_maximo) {
    make_plain(Block::Dirt, 20.0f);
    step(kHoldJump);
    CHECK_LE(g_physics.flight.throttle, 0.25f);
    const int frames = (int)std::lround(0.2f/kFrame);
    for (int i = 0; i < frames; ++i) step(kHoldJump);
    CHECK_GE(g_physics.flight.throttle, 0.95f);

    // Da arrancada ao teto de subida o ganho por quadro so' diminui.
    REQUIRE(play_until(3.0f, kHoldJump, [] { return climb_rate() > 1.0f; }));
    float last = climb_rate(), gain = 1e9f;
    for (int i = 0; i < 90; ++i) {
        step(kHoldJump);
        CHECK_LE(climb_rate() - last, gain + 1e-3f);
        gain = climb_rate() - last;
        last = climb_rate();
    }
    CHECK_LE(gain, 0.02f);
    CHECK_GE(last, 5.0f);
    CHECK_LE(last, 6.0f);
}

TEST(fisica, soltar_o_jato_ainda_sobe_faz_o_arco_e_cai) {
    lift_off(10.0f);
    play(1.5f, kHoldJump);
    const float let_go = g_player.pos_y;
    float top = let_go, seconds = 0.0f;
    while (climb_rate() > 0.0f && seconds < 2.0f) {
        step(kIdle);
        seconds += kFrame;
        top = std::max(top, g_player.pos_y);
    }
    CHECK_GE(seconds, 0.3f);
    CHECK_GE(top - let_go, 0.8f);
    CHECK_LE(top - let_go, 3.0f);
    CHECK(play_until(6.0f, kIdle, standing));
    CHECK_EQ(g_player.hp, 100);
}

TEST(fisica, no_ar_a_velocidade_nasce_da_inclinacao_do_corpo) {
    lift_off(15.0f);
    step(kFlyAhead);
    CHECK_LE(pace_of(g_player.vel), 0.3f);      // nao arranca de uma vez
    play(0.4f, kFlyAhead);
    const float early = pace_of(g_player.vel);
    CHECK_GE(flight_lean_degrees(g_physics.flight, g_physics_cfg.gravity), 20.0f);
    CHECK_LE(flight_lean_degrees(g_physics.flight, g_physics_cfg.gravity), kMaxLeanDegrees + 0.1f);
    CHECK_LE(early, 6.0f);
    play(1.6f, kFlyAhead);
    const float top = g_physics_cfg.max_speed*g_physics_cfg.run_multiplier*g_physics_cfg.jetpack_speed_mult;
    CHECK_GE(pace_of(g_player.vel), 0.88f*top);
    CHECK_LE(pace_of(g_player.vel), 1.02f*top);

    // Freia inclinando para tras, ainda andando para a frente.
    play(0.3f, {{-1.0f, 0.0f}, true, true});
    CHECK_LE(g_physics.flight.lean.x, -8.0f);
    CHECK_GE(g_player.vel.x, 3.0f);
}

TEST(fisica, soltar_a_direcao_mantem_parte_do_embalo) {
    lift_off(15.0f);
    play(2.0f, kFlyAhead);
    const float speed = pace_of(g_player.vel);
    step(kHoldJump);
    CHECK_GE(pace_of(g_player.vel), 0.95f*speed);
    play(0.5f, kHoldJump);
    CHECK_GE(pace_of(g_player.vel), 0.45f*speed);
    play(3.0f, kHoldJump);
    CHECK_LE(pace_of(g_player.vel), 0.10f*speed);
}

TEST(fisica, devagar_ajusta_fino_e_depressa_faz_curva_aberta) {
    // Um toque na direcao anda pouco.
    lift_off(15.0f);
    const Vec2 from = g_player.pos;
    play(0.12f, {{1.0f, 0.0f}, false, true});
    play(1.5f, kHoldJump);
    CHECK_LE(pace_of(vec2_sub(g_player.pos, from)), 1.2f);

    lift_off(15.0f);
    play(1.6f, kFlyAhead);
    const Vec2 turn_at = g_player.pos;
    REQUIRE(play_until(3.0f, {{0.0f, 1.0f}, true, true}, [] { return g_player.vel.x < 1.0f; }));
    CHECK_GE(g_player.pos.x - turn_at.x, 3.0f);
}

TEST(fisica, com_toques_no_jato_ele_se_sustenta) {
    lift_off(10.0f);
    const float altitude = g_player.pos_y;
    float low = altitude, high = altitude;
    for (int i = 0; i < 6*60; ++i) {
        step({{0.0f, 0.0f}, false, g_player.pos_y + 0.25f*climb_rate() < altitude});
        low = std::min(low, g_player.pos_y);
        high = std::max(high, g_player.pos_y);
    }
    CHECK_LE(high - low, 2.5f);
    CHECK_GE(g_player.jetpack_fuel, 10.0f);
}

TEST(fisica, descer_controlado_gasta_menos_e_pousa_manso) {
    lift_off(25.0f);
    PlayerPhysicsInput down;
    down.descend_held = true;
    float fastest = 0.0f;
    bool landed = false;
    for (int i = 0; i < 10*60 && !landed; ++i) {
        step_player_physics(down, kFrame);
        if (i > 60) fastest = std::max(fastest, -climb_rate());
        landed = standing();
    }
    CHECK(landed);
    CHECK_LE(fastest, 8.0f);
    CHECK_EQ(g_player.hp, 100);
}

// O que um tanque rende nao mudou: a campanha conta com a subida ao pico e ao vulcao. E tocar Espaco depressa nao rende
// mais do que segurar: o empuxo que sobrava depois de soltar era de graca, e um tanque subia 59 m em vez de 38.
TEST(fisica, um_tanque_rende_a_mesma_altura_e_distancia) {
    constexpr float kOldTankHeight = 37.9f, kOldTankRange = 75.0f;      // medidos no voo antigo, andando
    struct Flown { float top, away; };
    // Um voo so', ate' tocar o chao (nele o tanque recarrega). `on` e `off` em quadros, depois de `held` segurando.
    const auto fly = [](const Controls& controls, int on = 1, int off = 0, int held = 0) {
        make_plain();
        const Vec2 from = g_player.pos = {6.0f, (float)kMid};     // de ponta a ponta do mapa de teste
        reset_player_physics_runtime(true);
        Flown flown{};
        for (int i = 0; i < 60*60; ++i) {
            Controls now = controls;
            now.jump = g_player.jetpack_fuel > 0.0f && (i < held || i % (on + off) < on);
            now.down = controls.down && g_player.jetpack_fuel > 0.0f && !now.jump;
            step(now);
            flown.top = std::max(flown.top, g_player.pos_y - kFloor);
            flown.away = pace_of(vec2_sub(g_player.pos, from));
            if (i > 10 && g_player.pos_y - kFloor < 0.2f) break;       // quicar no chao e' pulo, e nao sai do tanque
        }
        return flown;
    };
    const Flown up = fly({}), walking = fly({{1.0f, 0.0f}, false}), running = fly({{1.0f, 0.0f}, true});
    CHECK_GE(up.top, kOldTankHeight);
    CHECK_LE(up.top, 1.06f*kOldTankHeight);
    CHECK_GE(walking.away, 0.85f*kOldTankRange);
    CHECK_LE(walking.away, 1.10f*kOldTankRange);
    CHECK_NEAR(up.top, 38.3f, 0.5f);
    CHECK_NEAR(walking.away, 68.0f, 1.5f);
    CHECK_NEAR(running.away, 94.0f, 2.0f);

    const bool telling = std::getenv("VOO_DIARIO") != nullptr;
    if (telling) std::printf("      segurando: %.1f m de altura, %.1f m andando, %.1f m correndo\n", up.top, walking.away, running.away);
    struct Rhythm { const char* name; int on, off; };
    for (const Rhythm& r : {Rhythm{"2 toques/s", 15, 15}, {"5 toques/s", 6, 6}, {"7,5 toques/s", 4, 4}, {"15 toques/s", 2, 2},
                            {"2 toques/s curtos", 8, 22}, {"5 toques/s curtos", 4, 8}, {"5 toques/s longos", 8, 4}, {"30 toques/s", 1, 1},
                            {"meio segundo sim, um quarto nao", 30, 15}})
        for (const int held : {0, 30, 60}) {
            CASE(r.name << ", depois de " << held << " quadros segurando");
            const Flown tapped = fly({}, r.on, r.off, held), walked = fly({{1.0f, 0.0f}, false}, r.on, r.off, held),
                        ran = fly({{1.0f, 0.0f}, true}, r.on, r.off, held),
                        swapped = fly({{1.0f, 0.0f}, false, false, true}, r.on, r.off, held);     // Ctrl entre os toques
            if (telling) std::printf("      %s (+%d): %.1f m de altura, %.1f m andando, %.1f m correndo, %.1f m com Ctrl\n", r.name, held, tapped.top, walked.away, ran.away, swapped.away);
            CHECK_LE(tapped.top, 1.05f*up.top);
            CHECK_LE(walked.away, 1.05f*walking.away);
            CHECK_LE(ran.away, 1.05f*running.away);
        }
}

// Os dois juntos seguram a altura, e o empuxo inteiro continua aceso: gastando menos, pairar levaria mais longe que voar.
TEST(fisica, subir_e_descer_ao_mesmo_tempo_gasta_como_subir) {
    const auto spent = [](bool down) {
        lift_off(10.0f);
        const float before = g_player.jetpack_fuel;
        play(3.0f, {{1.0f, 0.0f}, true, true, down});
        return before - g_player.jetpack_fuel;
    };
    CHECK_NEAR(spent(true), spent(false), 0.1f);
    CHECK_NEAR(spent(false), 3.0f*g_physics_cfg.jetpack_fuel_consume, 0.5f);
}

TEST(fisica, voo_igual_a_30_60_e_144_quadros) {
    const auto flight = [](float fps) {
        make_plain();
        const float frame = 1.0f/fps;
        const auto hold = [&](float seconds, const Controls& controls) {
            for (int i = 0; i < (int)std::lround(seconds*fps); ++i) step(controls, frame);
        };
        hold(1.5f, kFlyAhead);
        hold(0.5f, kDriftAhead);
        hold(1.0f, {{0.0f, 1.0f}, true, true});
        hold(0.5f, kIdle);
        return Vec3{g_player.pos.x, g_player.pos_y, g_player.pos.y};
    };
    const Vec3 at60 = flight(60.0f);
    for (const float fps : {30.0f, 144.0f}) {
        CASE(fps << " quadros por segundo");
        CHECK_LE(vec3_length(vec3_sub(flight(fps), at60)), 0.5f);
    }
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

// Relato: "cai na agua e nao consigo sair". Com e sem combustivel, perto e longe da margem.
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
                        CHECK_NEAR(g_player.pos_y, terrain_support_y(*g_world, g_player.pos.x, g_player.pos.y), 0.01f);
                        const float lip = bank_units == 0 ? 0.2f : 0.0f;   // margem rente: a beira sobe para segurar a agua
                        CHECK_GE(g_player.pos_y, bank - 0.01f);
                        CHECK_LE(g_player.pos_y, bank + lip + 0.01f);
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

// Poca, buraco inundado e canal estreito, com a margem um degrau acima: sai andando para qualquer lado.
TEST(fisica, sai_de_agua_estreita_com_margem_de_ate_um_metro) {
    for (int half : {0, 1, 2}) {
        for (int bank_units = 0; bank_units <= 4; ++bank_units) {
            for (int direction = 0; direction < 16; ++direction) {
                CASE("agua de " << 2 * half + 1 << " colunas, margem " << bank_units * kHeightScale << ", direcao " << direction);
                make_lake(half, 0.0f, bank_units);
                g_player.jetpack_fuel = 0.0f;
                play(6.0f, {compass(direction, 16)});
                CHECK(standing());
                CHECK(!g_physics.in_water);
                CHECK_NEAR(g_player.pos_y, kFloor + bank_units * kHeightScale, 0.01f);
            }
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
                CHECK_NEAR(g_player.pos_y, kFloor, 0.05f);   // o pe encosta no comeco do barranco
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
            CHECK_NEAR(g_player.pos_y, kFloor + 1.0f, 0.05f);   // rente ao pe do paredao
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
            place_player(soil({(float)kMid, (float)kMid}));   // a beirada da descida ja' e' arredondada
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

// ==================================================================== encostas

// Mede o que o jogador ve: a posicao desenhada, que interpola os passos de fisica.
TEST(fisica, sobe_e_desce_rampas_em_velocidade_estavel_sem_sair_do_chao) {
    const Vec2 uphills[] = {{1.0f, 0.0f}, {0.0f, -1.0f}, {0.7071f, 0.7071f}, {0.8944f, -0.4472f}};
    for (float degrees : {10.0f, 25.0f, 40.0f}) {
        for (int fps : {30, 60, 144}) {
            for (const Vec2& uphill : uphills) {
                for (bool climbing : {true, false}) {
                    CASE((climbing ? "subindo " : "descendo ") << degrees << " graus a " << fps << " quadros, encosta ("
                         << uphill.x << "," << uphill.y << ")");
                    make_slope(degrees, uphill);
                    const float frame = 1.0f / (float)fps;
                    const Controls walk{vec2_scale(uphill, climbing ? 1.0f : -1.0f)};
                    step(kIdle, frame);
                    for (int i = 0; i < fps / 2; ++i) step(walk, frame);

                    float slowest = 1e9f, fastest = 0.0f, worst_gap = 0.0f;
                    int airborne = 0;
                    const Vec2 start = g_player.pos;
                    for (int i = 0; i < 4 * fps; ++i) {
                        const Vec2 before = g_physics.render_pos;
                        step(walk, frame);
                        const float speed = vec2_length(vec2_sub(g_physics.render_pos, before)) / frame;
                        slowest = std::min(slowest, speed);
                        fastest = std::max(fastest, speed);
                        worst_gap = std::max(worst_gap, std::fabs(g_physics.render_pos_y - soil(g_physics.render_pos)));
                        if (!g_player.on_ground) ++airborne;
                    }
                    CHECK_EQ(airborne, 0);
                    CHECK_LE(fastest - slowest, 0.12f * fastest);
                    CHECK_GE(vec2_length(vec2_sub(g_player.pos, start)), 4.0f * g_physics_cfg.max_speed * 0.85f);
                    CHECK_LE(worst_gap, 0.02f);   // o pe toca onde o solo esta'
                }
            }
        }
    }
}

TEST(fisica, parado_na_rampa_nao_escorrega) {
    for (float degrees : {10.0f, 25.0f, 40.0f}) {
        for (int direction = 0; direction < 8; ++direction) {
            CASE(degrees << " graus, direcao " << direction);
            make_slope(degrees, compass(direction, 8));
            play(0.2f, kIdle);
            const Vec2 start = g_player.pos;
            play(3.0f, kIdle);
            CHECK_LE(vec2_length(vec2_sub(g_player.pos, start)), 1e-3f);
            CHECK(g_player.on_ground);
        }
    }
}

TEST(fisica, paredao_de_60_graus_escorrega_e_nao_se_escala_pulando) {
    for (int direction = 0; direction < 8; ++direction) {
        const Vec2 uphill = compass(direction, 8);
        for (int hop : {0, 6, 20, 1000}) {   // 0 = parado; senao empurra morro acima alternando o pulo a cada `hop` quadros
            CASE("direcao " << direction << (hop ? ", empurrando com o pulo a cada " : ", parado ") << hop);
            make_slope(60.0f, uphill);
            g_player.jetpack_fuel = 0.0f;
            const float start = g_player.pos_y;
            float highest = start;
            for (int frame = 0; frame < 3 * 60; ++frame) {
                g_player.jetpack_fuel = 0.0f;
                step(hop ? Controls{uphill, true, (frame / hop) % 2 == 0} : kIdle);
                highest = std::max(highest, g_player.pos_y);
            }
            CHECK_LE(g_player.pos_y, start - 4.0f);
            CHECK_LE(highest, start + 0.5f);
        }
    }
}

// Relato: "microquedas constantes em terreno irregular".
TEST(fisica, terreno_irregular_nao_treme_nem_derruba) {
    for (unsigned seed : {1u, 2u, 3u}) {
        for (int direction = 0; direction < 6; ++direction) {
            CASE("terreno " << seed << ", direcao " << direction);
            make_rough_ground(seed);
            const Controls walk{compass(direction, 6), true};
            play(0.3f, walk);
            int airborne = 0;
            float worst_jolt = 0.0f, previous_rise = 0.0f;
            for (int frame = 0; frame < 5 * 60; ++frame) {
                const float before = g_physics.render_pos_y;
                step(walk);
                const float rise = g_physics.render_pos_y - before;
                if (frame > 0) worst_jolt = std::max(worst_jolt, std::fabs(rise - previous_rise));
                previous_rise = rise;
                if (!g_player.on_ground) ++airborne;
            }
            CHECK_EQ(airborne, 0);
            CHECK_LE(worst_jolt, 0.08f);   // um degrau antigo de 0,25 m aparecia inteiro num quadro

            play(0.5f, kIdle);
            const Vec2 stopped = g_player.pos;
            const float altitude = g_player.pos_y;
            play(2.0f, kIdle);
            CHECK_LE(vec2_length(vec2_sub(g_player.pos, stopped)), 1e-3f);
            CHECK_NEAR(g_player.pos_y, altitude, 1e-3f);
        }
    }
}

// Relato: jogador preso no buraco que ele mesmo cavou. So' o tanque vazio, porque com a mochila sai facil.
TEST(fisica, sai_de_buraco_de_uma_coluna) {
    for (int depth_units : {4, 8}) {
        for (int direction = 0; direction < 8; ++direction) {
            for (bool jumping : {true, false}) {
                CASE("buraco de " << depth_units * kHeightScale << " m, direcao " << direction << (jumping ? " pulando" : " andando"));
                make_plain();
                g_world->set_height(kMid, kMid, (int16_t)(kFloorUnits - depth_units));
                place_player(soil({(float)kMid, (float)kMid}));
                play(0.5f, kIdle);
                CHECK(standing());
                CHECK_LE(g_player.pos_y, kFloor - 0.6f);

                const Vec2 out = compass(direction, 8);
                for (int frame = 0; frame < 3 * 60; ++frame) {
                    g_player.jetpack_fuel = 0.0f;
                    step({out, false, jumping && frame < 10});
                }
                CHECK_NEAR(g_player.pos_y, kFloor, 0.01f);
                CHECK_GE(vec2_length(vec2_sub(g_player.pos, {(float)kMid, (float)kMid})), 3.0f);
            }
        }
    }
}

// Fundo demais para escalar: o jogador para de pe la' embaixo, a mochila recarrega e o tira dali.
TEST(fisica, sai_de_poco_fundo_com_a_mochila) {
    for (int half : {0, 1}) {
        for (int depth_units : {12, 24, 36}) {
            for (int direction = 0; direction < 8; ++direction) {
                CASE("poco de " << 2 * half + 1 << " colunas e " << depth_units * kHeightScale << " m, direcao " << direction);
                make_plain();
                fill(kMid - half, kMid - half, kMid + half, kMid + half, Block::Dirt, kFloorUnits - depth_units);
                place_player(kFloor - depth_units * kHeightScale);
                g_player.jetpack_fuel = 0.0f;
                play(5.0f, kIdle);
                CHECK(standing());
                CHECK_GE(g_player.jetpack_fuel, 99.0f);
                CHECK(play_until(6.0f, {compass(direction, 8), false, true}, [&] { return g_player.pos_y > kFloor + 0.5f; }));
                play(1.0f, {compass(direction, 8)});
                CHECK(play_until(4.0f, kIdle, standing));
                CHECK_NEAR(g_player.pos_y, kFloor, 0.01f);
            }
        }
    }
}

// ==================================================================== blocos e construcoes

TEST(fisica, nao_atravessa_parede_de_bloco) {
    for (const Orientation& o : kOrientations) {
        for (int fps : {30, 60, 144}) {
            for (float slide : {0.0f, 0.6f, 1.7f, 6.0f}) {   // de frente ate' quase rente
                for (int layers : {1, 3}) {
                    CASE(o << ", " << fps << " quadros, lado " << slide << ", parede de " << layers);
                    make_plain();
                    o.for_each_across(4, -kFar, kFar, [&](int x, int z) {
                        for (int layer = 0; layer < layers; ++layer) g_world->stack_push(x, z, Block::Stone);
                    });
                    float farthest = 0.0f, deepest = 0.0f;
                    for (int frame = 0; frame < 4 * fps; ++frame) {
                        g_player.jetpack_fuel = 0.0f;
                        const bool jump = layers == 3 && (frame / (fps / 4)) % 2 == 0;   // 1,37 m de pulo nao vence 3 m
                        step({o.direction(1.0f, slide), true, jump}, 1.0f / (float)fps);
                        farthest = std::max(farthest, o.advance());
                        deepest = std::max(deepest, depth_inside_block());
                    }
                    CHECK_LE(farthest, 3.5f - g_player.w * 0.5f + 0.001f);
                    CHECK_LE(deepest, 0.0f);
                    CHECK_GE(o.drift(), slide > 1.0f ? 5.0f : -0.01f);   // desliza ao longo dela, nao gruda
                }
            }
        }
    }
}

// Pilhas, rochas e modulos espalhados numa encosta irregular, com o jogador correndo, pulando e voando.
TEST(fisica, corpo_nunca_entra_em_bloco) {
    for (unsigned seed : {1u, 2u, 3u, 4u}) {
        CASE("mundo " << seed);
        make_rough_ground(seed);
        std::mt19937 random(seed);
        const auto pick = [&](int count) { return (int)(random() % (unsigned)count); };
        for (int i = 0; i < 2500; ++i) {
            const int x = pick(kSize), z = pick(kSize);
            if (std::abs(x - kMid) < 3 && std::abs(z - kMid) < 3) continue;
            if (pick(3) == 0) g_world->set(x, z, pick(2) ? Block::Iron : Block::OxygenGenerator);
            else for (int layer = pick(4); layer >= 0; --layer) g_world->stack_push(x, z, Block::Stone);
        }
        Controls controls;
        float deepest = 0.0f, buried = 0.0f;
        for (int frame = 0; frame < 3 * 60 * 60; ++frame) {
            if (frame % 25 == 0) controls = {compass(pick(16), 16), pick(2) == 0, pick(3) == 0};
            step(controls);
            deepest = std::max(deepest, depth_inside_block());
            buried = std::max(buried, soil(g_player.pos) - g_player.pos_y);
        }
        CHECK_LE(deepest, kStepOver);
        CHECK_LE(buried, 0.001f);
    }
}

namespace {

// Planicie com a base e o complexo de interiores de verdade.
void make_base_on_plain() {
    delete g_world;
    g_world = new World(1024, 512, 1, false);
    std::fill(g_world->heightmap.begin(), g_world->heightmap.end(), (int16_t)kFloorUnits);
    spawn_player_new_game(*g_world);
}

}  // namespace

// Regra do dono: a base e' macica. Andar e correr contra ela de todos os lados nunca entra nela.
TEST(fisica, base_continua_solida_e_pisavel) {
    make_base_on_plain();
    play(1.0f, kIdle);
    CHECK(standing());
    CHECK_LE(depth_inside_block(), 0.0f);

    for (int direction = 0; direction < 48; ++direction) {
        CASE("chegando pela direcao " << direction << " de 48");
        const Vec2 outward = compass(direction, 48);
        g_player.pos = {(float)g_base_x + outward.x * 55.0f, (float)g_base_y + outward.y * 55.0f};
        stand_player_at(*g_world, g_player.pos.x, g_player.pos.y);
        reset_player_physics_runtime(true);
        float deepest = 0.0f;
        int airborne = 0;
        for (int frame = 0; frame < 12 * 60; ++frame) {
            step({vec2_scale(outward, -1.0f), true});
            deepest = std::max(deepest, depth_inside_block());
            if (!g_player.on_ground) ++airborne;
        }
        CHECK_LE(deepest, 0.0f);
        CHECK_EQ(airborne, 0);   // o degrau da plataforma se sobe andando
        CHECK_GE(std::hypot(g_player.pos.x - g_base_x, g_player.pos.y - g_base_y), 5.0f);
    }
}

TEST(fisica, interiores_tem_parede_e_teto) {
    make_base_on_plain();
    for (int room = 0; room < kInteriorCount; ++room) {
        for (int direction = 0; direction < 8; ++direction) {
            CASE(kInteriors[room].name << ", direcao " << direction);
            teleport_player_to(kInteriorDistrictX + kInteriors[room].spawn_x, kInteriorDistrictZ + kInteriors[room].spawn_z);
            const float ceiling = interior_ceiling_at(g_player.pos.x, g_player.pos.y);
            CHECK_NEAR(g_player.pos_y, interior_floor_y(), 0.01f);
            CHECK_GE(ceiling - interior_floor_y(), 5.0f);

            float highest = 0.0f;
            bool left = false;
            for (int frame = 0; frame < 8 * 60; ++frame) {
                g_player.jetpack_fuel = 100.0f;
                step({compass(direction, 8), true, true});
                const float here = interior_ceiling_at(g_player.pos.x, g_player.pos.y);
                highest = std::max(highest, g_player.pos_y + g_physics_cfg.collider_height - here);
                left = left || interior_at(g_player.pos.x, g_player.pos.y) < 0;
            }
            CHECK_LE(highest, 0.001f);
            CHECK(!left);
            CHECK(play_until(6.0f, kIdle, standing));
            CHECK_LE(depth_inside_block(), kStepOver);
        }
    }
}

// ==================================================================== criaturas e meteoro

TEST(fisica, criatura_anda_com_o_pe_no_chao) {
    for (float degrees : {0.0f, 25.0f, 40.0f}) {
        for (bool chasing : {false, true}) {
            CASE("encosta de " << degrees << (chasing ? ", perseguindo" : ", vagando"));
            make_slope(degrees, {0.8f, 0.6f});
            for (int z = 0; z < kSize; z += 9) fill(0, z, kSize - 1, z, Block::Dirt, g_world->height_at(kMid, z) + 3);
            if (!chasing) notify_player_respawned();
            for (int i = 0; i < kEnemyTypeCount * 2; ++i) {
                const Vec2 at = vec2_add({(float)kMid, (float)kMid}, vec2_scale(compass(i, kEnemyTypeCount * 2), 9.0f));
                g_creatures.push_back(make_creature((EnemyType)(i % kEnemyTypeCount), at.x, at.y));
            }
            float worst = 0.0f, walked = 0.0f;
            for (int frame = 0; frame < 6 * 60; ++frame) {
                const Vec2 before = {g_creatures[0].x, g_creatures[0].z};
                update_creatures(kFrame);
                REQUIRE(!g_creatures.empty());
                walked += vec2_length(vec2_sub({g_creatures[0].x, g_creatures[0].z}, before));
                for (const Creature& c : g_creatures) worst = std::max(worst, std::fabs(c.y - soil({c.x, c.z})));
            }
            CHECK_LE(worst, 0.01f);
            CHECK_GE(walked, 2.0f);
        }
    }
}

// O teto antigo de 255 unidades afundaria a borda de toda cratera das planicies altas.
TEST(fisica, cratera_em_chao_alto_nao_rebaixa_o_entorno) {
    for (int ground_units : {kFloorUnits, 360, 1200}) {
        CASE("chao a " << ground_units << " unidades");
        make_plain();
        fill(0, 0, kSize - 1, kSize - 1, Block::Dirt, ground_units);
        carve_meteor_crater(*g_world, kMid, kMid);

        int lowest = ground_units, highest = ground_units, changed_outside = 0, sunk_rim = 0;
        for (int z = 0; z < kSize; ++z) {
            for (int x = 0; x < kSize; ++x) {
                const int height = g_world->height_at(x, z);
                const float distance = std::hypot((float)(x - kMid), (float)(z - kMid));
                lowest = std::min(lowest, height);
                highest = std::max(highest, height);
                if (distance >= 13.5f && height != ground_units) ++changed_outside;
                if (distance >= 9.0f && height < ground_units) ++sunk_rim;
            }
        }
        CHECK_EQ(changed_outside, 0);
        CHECK_EQ(sunk_rim, 0);
        CHECK_EQ(lowest, ground_units - 16);
        CHECK_EQ(highest, ground_units + 4);
    }
}

TEST(fisica, sai_andando_da_cratera) {
    for (int direction = 0; direction < 16; ++direction) {
        CASE("direcao " << direction);
        make_plain();
        carve_meteor_crater(*g_world, kMid, kMid);
        for (Block& block : g_world->tiles) {
            if (block == Block::Iron || block == Block::Stone) block = Block::Air;   // minerio exige pulo
        }
        place_player(soil({(float)kMid, (float)kMid}));
        play(0.2f, kIdle);
        int airborne = 0;
        for (int frame = 0; frame < 5 * 60; ++frame) {
            step({compass(direction, 16)});
            if (!g_player.on_ground) ++airborne;
        }
        CHECK_EQ(airborne, 0);
        CHECK_NEAR(g_player.pos_y, kFloor, 0.01f);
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

// O passo fixo e' de 120 Hz. Acima disso ha quadros sem passo nenhum, e o aperto que cai num deles tem
// que valer no passo seguinte.
TEST(fisica, pulo_nao_se_perde_acima_de_120_quadros) {
    const float frame = 1.0f / 240.0f;
    for (int wait = 0; wait < 4; ++wait) {
        CASE("aperto no quadro " << wait);
        make_plain();
        for (int i = 0; i < 60 + wait; ++i) step(kIdle, frame);
        for (int i = 0; i < 6; ++i) step(kHoldJump, frame);
        CHECK_GE(g_player.pos_y, kFloor + 0.05f);
    }
}

// ==================================================================== ajustes em disco

// A bateria mede a fisica de fabrica. Falhou uma vez porque a pasta de dados guardava o physics_config.json
// de uma versao anterior (slope_limit_normal_y 0.70), e so' a rampa diagonal de 40 graus percebia.
TEST(fisica, bateria_roda_com_os_ajustes_de_fabrica) {
    const PhysicsConfig factory{};
    CHECK_NEAR(g_physics_cfg.slope_limit_normal_y, factory.slope_limit_normal_y, 1e-6f);
    CHECK_NEAR(g_physics_cfg.step_height, factory.step_height, 1e-6f);
    CHECK_NEAR(g_physics_cfg.max_speed, factory.max_speed, 1e-6f);
    CHECK_NEAR(g_physics_cfg.fixed_timestep, factory.fixed_timestep, 1e-6f);
}

// Versoes antigas semeavam o padrao da epoca; "ground_snap" so' existe no arquivo que elas escreviam.
TEST(fisica, ajuste_semeado_por_versao_antiga_nao_vale_para_sempre) {
    const std::string path = test_data_dir() + "physics_config.json";
    const PhysicsConfig before = g_physics_cfg;
    std::ofstream(path, std::ios::trunc) << "{ \"ground_snap\": 0.20, \"slope_limit_normal_y\": 0.70 }\n";

    reload_physics_config();
    CHECK_NEAR(g_physics_cfg.slope_limit_normal_y, PhysicsConfig{}.slope_limit_normal_y, 1e-6f);

    std::remove(path.c_str());
    g_physics_cfg = before;
}
