// Geracao do mundo: reprodutibilidade e as regras do dono do jogo que valem para qualquer semente.

#include "test_framework.h"

#include "player_physics.h"
#include "session_state.h"
#include "world.h"
#include "world_slots.h"

#include <algorithm>
#include <cmath>

extern int g_base_x, g_base_y;

namespace {

// As comparacoes geram varios mundos: um menor que o do jogo passa pelo mesmo gerador e custa pouco.
World small_world(unsigned seed) { return World(1024, 512, seed); }

bool same_world(const World& a, const World& b) {
    return a.sea_level == b.sea_level && a.ground == b.ground && a.tiles == b.tiles &&
           a.heightmap == b.heightmap && a.stack_height == b.stack_height;
}

// Partida nova no mundo de tamanho real. Gerar custa segundos, entao o processo gera um so'.
void start_real_game() {
    static const World generated(kWorldWidth, kWorldHeight, 42);
    session_state_restore();
    start_world_from_copy(generated);
}

}  // namespace

TEST(mundo, mesma_semente_gera_o_mesmo_mundo) {
    const World first = small_world(42);
    session_state_restore();   // como abrir o jogo de novo
    CHECK(same_world(first, small_world(42)));
}

KNOWN_FAILURE(mundo, mesma_semente_repete_o_mundo_na_mesma_sessao,
              "World::gen() sorteia fontes de lava e destrocos com o gerador global, que a semente do mundo nao reinicia") {
    const World first = small_world(42);
    CHECK(same_world(first, small_world(42)));
}

TEST(mundo, sementes_diferentes_geram_mundos_diferentes) {
    const World first = small_world(42);
    session_state_restore();
    CHECK(!same_world(first, small_world(43)));
}

TEST(mundo, partida_nova_comeca_em_chao_firme_e_livre) {
    start_real_game();
    const Vec2 start = g_player.pos;
    for (int frame = 0; frame < 3 * 60; ++frame) step_player_physics({}, 1.0f / 60.0f);
    CHECK(g_player.on_ground);
    CHECK(!g_physics.in_water);
    CHECK_NEAR(g_player.pos.x, start.x, 0.01f);
    CHECK_NEAR(g_player.pos.y, start.y, 0.01f);
    CHECK_EQ(g_player.hp, 100);
}

// Regra do dono: o planeta comeca morto e a vegetacao so' vem com a terraformacao.
TEST(mundo, sem_vegetacao_antes_de_terraformar) {
    start_real_game();
    auto is_plant = [](Block block) {
        return block == Block::Grass || block == Block::Wood || block == Block::Leaves;
    };
    CHECK_EQ(std::count_if(g_world->ground.begin(), g_world->ground.end(), is_plant), 0);
    CHECK_EQ(std::count_if(g_world->tiles.begin(), g_world->tiles.end(), is_plant), 0);
}

// Regra do dono: "nao quero o vulcao muito proximo da base". O gerador poe a cratera a mais de 215
// tiles; os riachos de lava descem poucas dezenas a partir dela.
TEST(mundo, nenhuma_lava_perto_da_base) {
    start_real_game();
    float nearest = 1e9f;
    for (int z = 0; z < g_world->h; ++z) {
        for (int x = 0; x < g_world->w; ++x) {
            if (g_world->get_ground(x, z) != Block::Lava) continue;
            nearest = std::min(nearest, std::hypot((float)(x - g_base_x), (float)(z - g_base_y)));
        }
    }
    CHECK_GE(nearest, 150.0f);
}
