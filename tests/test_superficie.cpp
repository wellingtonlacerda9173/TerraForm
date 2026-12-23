// Superficie do solo (src/terrain_surface.h): o relevo continuo que desenho, fisica, camera, criaturas
// e mira compartilham. O que se cobra aqui e' o contrato que cada um deles supoe verdadeiro.

#include "test_framework.h"

#include "game_clock.h"
#include "save_load.h"
#include "terrain_surface.h"
#include "world.h"

#include <algorithm>
#include <cmath>
#include <random>
#include <vector>

namespace {

constexpr int kSize = 96;
constexpr int kMid = kSize / 2;
constexpr int kFloorUnits = 40;
constexpr float kFloor = kFloorUnits * kHeightScale;

void fill(int x0, int z0, int x1, int z1, Block ground, int height_units) {
    for (int z = z0; z <= z1; ++z) {
        for (int x = x0; x <= x1; ++x) {
            g_world->set_ground(x, z, ground);
            g_world->set_height(x, z, (int16_t)height_units);
        }
    }
}

void make_plain() {
    delete g_world;
    g_world = new World(kSize, kSize, 1, false);
    fill(0, 0, kSize - 1, kSize - 1, Block::Dirt, kFloorUnits);
}

// Um pouco de tudo o que muda a superficie: colinas, penhascos, lagos, gelo, lava, base e pilhas.
void make_varied_world(unsigned seed) {
    make_plain();
    std::mt19937 random(seed);
    const auto pick = [&](int from, int to) { return from + (int)(random() % (unsigned)(to - from + 1)); };
    for (int z = 0; z < kSize; ++z) {
        for (int x = 0; x < kSize; ++x) {
            const float hills = 9.0f * std::sin(x * 0.13f) * std::cos(z * 0.09f) + 4.0f * std::sin((x + z) * 0.31f);
            g_world->set_height(x, z, (int16_t)(kFloorUnits + std::lround(hills)));
        }
    }
    const Block kinds[] = {Block::Water, Block::Water, Block::Ice, Block::Lava, Block::Sand, Block::BaseFloor};
    for (int i = 0; i < 40; ++i) {
        const int x = pick(2, kSize - 14), z = pick(2, kSize - 14);
        fill(x, z, x + pick(0, 10), z + pick(0, 10), kinds[random() % 6], kFloorUnits + pick(-14, 14));
    }
    for (int i = 0; i < 60; ++i) g_world->stack_push(pick(1, kSize - 2), pick(1, kSize - 2), Block::Stone);
}

std::vector<float> all_vertices() {
    std::vector<float> heights((size_t)(2 * kSize) * (size_t)(2 * kSize));
    terrain_grid_fill(*g_world, 0, 0, 2 * kSize, 2 * kSize, heights.data());
    return heights;
}

float surface(float x, float z) { return terrain_surface_y(*g_world, x, z); }

}  // namespace

TEST(superficie, chao_plano_fica_na_altura_do_mapa) {
    make_plain();
    for (float x = 10.0f; x < 20.0f; x += 0.37f) {
        CHECK_NEAR(surface(x, 15.3f), kFloor, 1e-4f);
        CHECK_NEAR(terrain_surface_normal(*g_world, x, 15.3f).y, 1.0f, 1e-5f);
    }
}

// A malha guardada e a fisica consultam em ordens diferentes: a resposta nao pode depender disso.
TEST(superficie, resposta_nao_depende_da_ordem_das_consultas) {
    make_varied_world(7);
    const std::vector<float> before = all_vertices();
    std::mt19937 random(3);
    int differences = 0;
    for (int i = 0; i < 20000; ++i) {
        const int hx = (int)(random() % (2 * kSize)), hz = (int)(random() % (2 * kSize));
        if (terrain_grid_y(*g_world, hx, hz) != before[(size_t)hz * (2 * kSize) + (size_t)hx]) ++differences;
    }
    CHECK_EQ(differences, 0);
    CHECK(all_vertices() == before);
}

TEST(superficie, salvar_e_carregar_devolve_o_mesmo_relevo) {
    make_varied_world(11);
    const std::vector<float> before = all_vertices();
    const std::string path = test_data_dir() + "superficie.sav";
    REQUIRE(save_game(path.c_str()));
    make_plain();
    REQUIRE(load_game(path.c_str()));
    REQUIRE(g_world->w == kSize && g_world->h == kSize);
    CHECK(all_vertices() == before);
}

TEST(superficie, lote_igual_ao_ponto_a_ponto) {
    make_varied_world(5);
    // Blocos que comecam em par e em impar, e que passam da borda do mapa.
    const struct { int hx, hz, nx, nz; } blocks[] = {
        {0, 0, 65, 65}, {31, 18, 65, 65}, {40, 41, 1, 1}, {-9, -6, 40, 30}, {2 * kSize - 20, 2 * kSize - 21, 45, 45},
    };
    for (const auto& block : blocks) {
        CASE("bloco em " << block.hx << "," << block.hz);
        std::vector<float> heights((size_t)block.nx * (size_t)block.nz);
        terrain_grid_fill(*g_world, block.hx, block.hz, block.nx, block.nz, heights.data());
        int differences = 0;
        for (int z = 0; z < block.nz; ++z) {
            for (int x = 0; x < block.nx; ++x) {
                const float alone = terrain_grid_y(*g_world, block.hx + x, block.hz + z);
                if (alone != heights[(size_t)z * (size_t)block.nx + (size_t)x]) ++differences;
            }
        }
        CHECK_EQ(differences, 0);
    }
}

// O desenho liga vertices; a fisica pergunta pontos. Em cima de um vertice os dois tem que concordar, e
// entre dois lados de uma aresta da malha nao pode haver salto.
TEST(superficie, sem_fresta_entre_celulas) {
    make_varied_world(9);
    float worst_vertex = 0.0f, worst_seam = 0.0f;
    for (int hz = 2; hz < 2 * kSize - 2; ++hz) {
        for (int hx = 2; hx < 2 * kSize - 2; ++hx) {
            const float x = hx * 0.5f, z = hz * 0.5f;
            worst_vertex = std::max(worst_vertex, std::fabs(surface(x, z) - terrain_grid_y(*g_world, hx, hz)));
            constexpr float kHair = 1e-4f;
            worst_seam = std::max(worst_seam, std::fabs(surface(x - kHair, z + 0.2f) - surface(x + kHair, z + 0.2f)));
            worst_seam = std::max(worst_seam, std::fabs(surface(x + 0.2f, z - kHair) - surface(x + 0.2f, z + kHair)));
            // As duas diagonais, por dentro da celula.
            worst_seam = std::max(worst_seam, std::fabs(surface(x + 0.25f - kHair, z + 0.25f) - surface(x + 0.25f + kHair, z + 0.25f)));
        }
    }
    CHECK_LE(worst_vertex, 1e-4f);
    CHECK_LE(worst_seam, 0.02f);   // a inclinacao maxima do mundo de teste, vezes os 0,2 mm da sonda
}

TEST(superficie, coluna_rigida_e_plana_de_borda_a_borda) {
    for (Block block : {Block::BaseFloor, Block::LandingPad, Block::DomeGlass}) {
        for (int around : {-6, -1, 1, 6}) {
            CASE(block_name(block) << " com o terreno em volta a " << around);
            make_plain();
            fill(0, 0, kSize - 1, kSize - 1, Block::Dirt, kFloorUnits + around);
            fill(kMid - 2, kMid - 2, kMid + 2, kMid + 2, block, kFloorUnits);
            float lowest = 1e9f, highest = -1e9f;
            for (float z = kMid - 2.5f; z <= kMid + 2.5f; z += 0.125f) {
                for (float x = kMid - 2.5f; x <= kMid + 2.5f; x += 0.125f) {
                    lowest = std::min(lowest, surface(x, z));
                    highest = std::max(highest, surface(x, z));
                }
            }
            CHECK_EQ(lowest, kFloor);
            CHECK_EQ(highest, kFloor);
        }
    }
}

TEST(superficie, modulo_e_pilha_tambem_sao_rigidos) {
    make_plain();
    fill(0, 0, kSize - 1, kSize - 1, Block::Dirt, kFloorUnits + 2);
    g_world->set_height(kMid, kMid, kFloorUnits);
    CHECK(!terrain_tile_is_rigid(*g_world, kMid, kMid));

    g_world->set(kMid, kMid, Block::OxygenGenerator);
    CHECK(terrain_tile_is_rigid(*g_world, kMid, kMid));
    CHECK_EQ(surface(kMid + 0.49f, kMid - 0.49f), kFloor);

    g_world->set(kMid, kMid, Block::Air);
    g_world->stack_push(kMid, kMid, Block::Stone);
    CHECK(terrain_tile_is_rigid(*g_world, kMid, kMid));
    CHECK_EQ(surface(kMid - 0.49f, kMid + 0.49f), kFloor);
}

TEST(superficie, buraco_de_um_metro_continua_buraco) {
    for (int half : {0, 1, 3}) {
        CASE("buraco de " << 2 * half + 1 << " colunas");
        make_plain();
        fill(kMid - half, kMid - half, kMid + half, kMid + half, Block::Dirt, kFloorUnits - 4);
        CHECK_LE(surface(kMid, kMid), kFloor - 0.85f);
        CHECK_NEAR(surface(kMid + half + 1.0f, kMid), kFloor, 0.01f);   // a borda nao cede
    }
}

TEST(superficie, penhasco_continua_alto) {
    make_plain();
    fill(kMid, 0, kSize - 1, kSize - 1, Block::Dirt, kFloorUnits + 40);
    CHECK_NEAR(surface(kMid - 1.0f, kMid), kFloor, 0.01f);
    CHECK_NEAR(surface((float)kMid, kMid), kFloor + 10.0f, 0.01f);
}

// A escada de uma unidade por coluna e' a encosta mais comum do mundo gerado.
TEST(superficie, escada_vira_rampa) {
    make_plain();
    for (int x = 0; x < kSize; ++x) fill(x, 0, x, kSize - 1, Block::Dirt, kFloorUnits + x);
    float largest = 0.0f;
    for (float x = 10.0f; x < kSize - 10.0f; x += 0.1f) {
        largest = std::max(largest, std::fabs(surface(x + 0.1f, 20.3f) - surface(x, 20.3f)));
    }
    CHECK_LE(largest, 0.04f);
}

TEST(superficie, normal_bate_com_a_inclinacao) {
    make_varied_world(21);
    std::mt19937 random(8);
    int compared = 0;
    float worst = 0.0f;
    for (int i = 0; i < 4000; ++i) {
        const float x = 4.0f + (float)(random() % 8800) * 0.01f, z = 4.0f + (float)(random() % 8800) * 0.01f;
        constexpr float kStep = 0.002f;
        const Vec3 normal = terrain_surface_normal(*g_world, x, z);
        CHECK_NEAR(vec3_length(normal), 1.0f, 1e-4f);
        // Perto de um vinco os dois lados tem inclinacoes diferentes e a diferenca finita mistura as duas.
        const float left = (surface(x, z) - surface(x - kStep, z)) / kStep, right = (surface(x + kStep, z) - surface(x, z)) / kStep;
        const float back = (surface(x, z) - surface(x, z - kStep)) / kStep, front = (surface(x, z + kStep) - surface(x, z)) / kStep;
        if (std::fabs(left - right) > 0.02f || std::fabs(back - front) > 0.02f) continue;
        const Vec3 expected = vec3_normalize({-right, 1.0f, -front});
        worst = std::max(worst, vec3_length(vec3_sub(normal, expected)));
        ++compared;
    }
    CHECK_GE(compared, 2500);
    CHECK_LE(worst, 0.03f);
}

TEST(superficie, leito_fica_abaixo_da_agua_e_aprofunda_longe_da_margem) {
    make_plain();
    fill(kMid - 12, kMid - 12, kMid + 12, kMid + 12, Block::Water, kFloorUnits);
    int covered = 0;
    for (float z = kMid - 12.0f; z <= kMid + 12.0f; z += 0.23f) {
        for (float x = kMid - 12.0f; x <= kMid + 12.0f; x += 0.23f) {
            float level = 0.0f;
            REQUIRE(terrain_water_level(*g_world, x, z, level));
            CHECK_NEAR(level, kFloor, 1e-4f);
            CHECK(surface(x, z) < level);
            ++covered;
        }
    }
    CHECK_GE(covered, 10000);
    const float first = kFloor - surface(kMid + 12.0f, kMid);
    CHECK_GE(first, 0.2f);    // praia: da' pe' na primeira coluna
    CHECK_LE(first, 0.6f);
    CHECK_NEAR(kFloor - surface(kMid, kMid), 3.0f, 0.05f);
    for (float x = kMid; x < kMid + 12.0f; x += 0.25f) CHECK_LE(surface(x, kMid), surface(x + 0.25f, kMid) + 1e-4f);
}

// O mapa so' sabe "agua" ou "terra" por coluna, entao toda margem inclinada e' uma escada. A linha d'agua
// que se ve tem que seguir a margem, nao os dentes.
TEST(superficie, margem_em_escada_tem_linha_dagua_suave) {
    for (float slope : {0.0f, 1.0f / 3.0f, 0.5f, 1.0f}) {
        for (int bank_units : {0, 1}) {
            CASE("margem que anda " << slope << " por coluna, " << bank_units << " acima da agua");
            make_plain();
            for (int z = 0; z < kSize; ++z) {
                const int shore = (int)std::floor(24.0f + slope * (float)z);
                fill(shore + 1, z, kSize - 1, z, Block::Dirt, kFloorUnits + bank_units);
                fill(0, z, shore, z, Block::Water, kFloorUnits);
            }
            float nearest = 1e9f, farthest = -1e9f;
            for (float z = 20.0f; z < 60.0f; z += 0.1f) {
                float x = 20.0f, level = 0.0f;
                while (x < kSize && terrain_water_level(*g_world, x, z, level)) x += 0.02f;
                const float offset = (x - slope * z) / std::hypot(1.0f, slope);
                nearest = std::min(nearest, offset);
                farthest = std::max(farthest, offset);
            }
            CHECK_LE(farthest - nearest, 0.45f);
        }
    }
}

TEST(superficie, agua_no_mundo_todo_cobre_um_leito) {
    for (unsigned seed : {1u, 2u, 3u, 4u}) {
        CASE("mundo " << seed);
        make_varied_world(seed);
        int above_water = 0;
        for (int z = 1; z < kSize - 1; ++z) {
            for (int x = 1; x < kSize - 1; ++x) {
                if (g_world->get_ground(x, z) != Block::Water || terrain_tile_is_rigid(*g_world, x, z)) continue;
                float level = 0.0f;
                if (!terrain_water_level(*g_world, (float)x, (float)z, level) || surface((float)x, (float)z) >= level) ++above_water;
            }
        }
        CHECK_EQ(above_water, 0);
    }
}

TEST(superficie, terra_seca_gelo_e_lava_nao_tem_agua) {
    for (Block ground : {Block::Dirt, Block::Ice, Block::Lava, Block::BaseFloor}) {
        CASE(block_name(ground));
        make_plain();
        fill(kMid - 4, kMid - 4, kMid + 4, kMid + 4, ground, kFloorUnits);
        float level = 0.0f;
        CHECK(!terrain_water_level(*g_world, (float)kMid, (float)kMid, level));
        CHECK_NEAR(surface((float)kMid, (float)kMid), kFloor, 1e-4f);
    }
}

// O maior alcance de uma mudanca: quem guarda malha confia nele para saber o que refazer.
TEST(superficie, mudanca_so_mexe_ate_o_alcance_declarado) {
    std::mt19937 random(17);
    for (int trial = 0; trial < 60; ++trial) {
        CASE("tentativa " << trial);
        make_varied_world(100u + (unsigned)trial);
        const std::vector<float> before = all_vertices();
        const int x = kMid + (int)(random() % 9) - 4, z = kMid + (int)(random() % 9) - 4;
        switch (trial % 4) {
            case 0: g_world->set_height(x, z, (int16_t)(kFloorUnits + (int)(random() % 30) - 15)); break;
            case 1: g_world->set_ground(x, z, Block::Water); break;
            case 2: g_world->set_ground(x, z, Block::BaseFloor); break;
            default: g_world->stack_push(x, z, Block::Stone); break;
        }
        const std::vector<float> after = all_vertices();
        int farthest = 0;
        for (int hz = 0; hz < 2 * kSize; ++hz) {
            for (int hx = 0; hx < 2 * kSize; ++hx) {
                const size_t i = (size_t)hz * (2 * kSize) + (size_t)hx;
                if (before[i] == after[i]) continue;
                farthest = std::max({farthest, std::abs(hx - 2 * x), std::abs(hz - 2 * z)});
            }
        }
        CHECK_LE(farthest, 2 * kTerrainSurfaceReach);
    }
}

// Beirada do mapa: sem abismo nem leitura fora dos vetores.
TEST(superficie, fora_do_mapa_repete_a_borda) {
    make_plain();
    CHECK_NEAR(surface(-3.0f, 10.0f), kFloor, 1e-4f);
    CHECK_NEAR(surface(kSize + 3.0f, kSize + 9.0f), kFloor, 1e-4f);
    CHECK_NEAR(terrain_grid_y(*g_world, -7, 2 * kSize + 5), kFloor, 1e-4f);
}
