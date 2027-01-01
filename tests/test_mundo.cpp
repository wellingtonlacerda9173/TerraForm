// Geracao do mundo: reprodutibilidade, os lugares que as missoes precisam e as regras do dono do jogo.

#include "test_framework.h"
#include "world_measures.h"

#include "config_io.h"
#include "config_types.h"
#include "player_physics.h"
#include "save_load.h"
#include "session_state.h"
#include "user_paths.h"
#include "world.h"
#include "world_slots.h"
#include "worldgen/generator.h"
#include "worldgen/layout.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <map>
#include <memory>

extern int g_base_x, g_base_y;
extern TerrainConfig g_terrain_cfg;

namespace {

// As comparacoes geram varios mundos: um menor que o do jogo passa pelo mesmo gerador e custa pouco.
World small_world(unsigned seed) { return World(1024, 512, seed); }

bool same_world(const World& a, const World& b) {
    return a.sea_level == b.sea_level && a.ground == b.ground && a.tiles == b.tiles &&
           a.heightmap == b.heightmap && a.stack_height == b.stack_height;
}

using measure::Tile;

constexpr unsigned kSeeds[] = {7, 42, 1337};

// Um mundo de tamanho real por semente, e onde o jogador pisa nele. Gerar custa segundos: o processo
// gera cada um uma vez so'.
struct Planet {
    World world;
    worldgen::Layout layout;
    Tile base;
    std::vector<uint8_t> reached;

    explicit Planet(unsigned seed)
        : world(kWorldWidth, kWorldHeight, seed)
        , layout(worldgen::make_layout(seed, kWorldWidth, kWorldHeight, g_terrain_cfg.mountain_height, g_terrain_cfg.volcano_height))
        , base(tile(layout.landing))
        , reached(measure::walkable_from(world, base)) {}

    // O layout e' pensado com o frio ao norte; o World pode estar espelhado.
    Tile tile(worldgen::Point p) const {
        return {(int)((layout.flip_x ? -p.x : p.x) + layout.half_x()), (int)((layout.flip_z ? -p.z : p.z) + layout.half_z())};
    }
    float meters(Tile t) const { return measure::meters(world, t.x, t.z); }
    float plain() const { return meters(base); }
};

const Planet& planet(unsigned seed) {
    static std::map<unsigned, std::unique_ptr<Planet>> planets;
    std::unique_ptr<Planet>& slot = planets[seed];
    if (!slot) slot = std::make_unique<Planet>(seed);
    return *slot;
}

void start_real_game() {
    const World& generated = planet(42).world;
    session_state_restore();
    start_world_from_copy(generated);
}

}  // namespace

TEST(mundo, mesma_semente_gera_o_mesmo_mundo) {
    const World first = small_world(42);
    session_state_restore();   // como abrir o jogo de novo
    CHECK(same_world(first, small_world(42)));
}

TEST(mundo, mesma_semente_repete_o_mundo_na_mesma_sessao) {
    const World first = small_world(42);
    small_world(7);   // outro mundo no meio nao pode deixar rastro
    CHECK(same_world(first, small_world(42)));
}

TEST(mundo, numero_de_threads_nao_muda_o_mundo) {
    World one(1024, 512, 42, false);
    worldgen::generate(one, g_terrain_cfg, 1);
    for (int workers : {2, 5, 8}) {
        CASE(workers << " threads");
        World many(1024, 512, 42, false);
        worldgen::generate(many, g_terrain_cfg, workers);
        CHECK(same_world(one, many));
    }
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

TEST(mundo, solo_nao_tem_materia_organica_nem_componente) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const std::vector<Block>& ground = planet(seed).world.ground;
        CHECK(std::all_of(ground.begin(), ground.end(), [](Block block) {
            return block == Block::Dirt || block == Block::Sand || block == Block::Basalt || block == Block::Snow ||
                   block == Block::Ice || block == Block::Water || block == Block::Lava;
        }));
    }
}

// ---- Relevo que se anda ----

TEST(mundo, base_fica_numa_planicie) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const Planet& p = planet(seed);
        int total = 0, uneven = 0;
        for (int dz = -125; dz <= 125; ++dz) {
            for (int dx = -125; dx <= 125; ++dx) {
                if (dx * dx + dz * dz > 125 * 125) continue;
                ++total;
                uneven += std::fabs(p.meters({p.base.x + dx, p.base.z + dz}) - p.plain()) > 6.0f;
            }
        }
        CHECK_LE(100.0f * (float)uneven / (float)total, 2.0f);   // as rochas e a cratera do gelo podem passar
    }
}

TEST(mundo, inclinacao_convida_a_andar) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const measure::Slopes slopes = measure::slopes(planet(seed).world);
        CHECK_GE(slopes.median, 4.0f);
        CHECK_LE(slopes.median, 8.0f);
        CHECK_LE(slopes.steep_percent, 6.0f);   // a serra e o canion ocupam uma boa parte do mapa
    }
}

TEST(mundo, quase_todo_o_mapa_e_alcancavel_a_pe) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        CHECK_GE(measure::reachable_percent(planet(seed).world, planet(seed).reached), 80.0f);
    }
}

// ---- Lugares ----

TEST(mundo, canion_longo_e_fundo_com_descidas_a_pe) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const Planet& p = planet(seed);
        std::vector<uint8_t> nearby(p.world.heightmap.size());
        float length = 0.0f, deepest = 0.0f, wall = 0.0f;
        for (size_t k = 1; k < p.layout.canyon.size(); ++k) {
            const worldgen::Point a = p.layout.canyon[k - 1], b = p.layout.canyon[k];
            const float step = worldgen::distance(a, b);
            const Tile floor = p.tile(b);
            for (int dz = -340; dz <= 340; ++dz)
                for (int dx = -340; dx <= 340; ++dx)
                    if (p.world.in_bounds(floor.x + dx, floor.z + dz)) nearby[(size_t)(floor.z + dz) * (size_t)p.world.w + (size_t)(floor.x + dx)] = 1;
            if (!p.world.in_bounds(floor.x, floor.z)) continue;

            // Fundo contra a mais baixa das duas bordas, em corte transversal.
            float rim = 1e9f;
            for (float side : {-1.0f, 1.0f}) {
                float top = 0.0f;
                for (float away = 60.0f; away <= 170.0f; away += 5.0f) {
                    const Tile t = p.tile({b.x - (b.z - a.z) / step * away * side, b.z + (b.x - a.x) / step * away * side});
                    if (p.world.in_bounds(t.x, t.z)) top = std::max(top, p.meters(t));
                }
                rim = std::min(rim, top);
            }
            const float depth = rim - p.meters(floor);
            deepest = std::max(deepest, depth);
            if (depth >= 15.0f) length += step;
            wall = std::max(wall, measure::tallest_wall(p.world, {floor.x - 120, floor.z - 120}, {floor.x + 120, floor.z + 120}, 30));
        }
        CHECK_GE(length, 1500.0f);
        CHECK_GE(deepest, 60.0f);
        CHECK_LE(deepest, 100.0f);   // a borda sobe com os morros em volta
        CHECK_GE(wall, 50.0f);
        CHECK_GE(measure::descents(p.world, p.plain() - 12.0f, p.plain() - 55.0f, 35.0f, [&](size_t i) { return nearby[i] != 0; }), 4);
    }
}

TEST(mundo, serra_alta_com_caminho_ate_perto_do_pico) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const Planet& p = planet(seed);
        const worldgen::MountainRange& range = p.layout.ranges.front();
        float peak = 0.0f, climbed = 0.0f;
        for (int z = 0; z < p.world.h; ++z) {
            for (int x = 0; x < p.world.w; ++x) {
                const float height = p.meters({x, z}) - p.plain();
                if (height <= climbed) continue;
                const float px = (float)x - p.layout.half_x(), pz = (float)z - p.layout.half_z();
                const worldgen::Point at = {p.layout.flip_x ? -px : px, p.layout.flip_z ? -pz : pz};
                if (worldgen::nearest_on_path(range.spine, at).distance > range.half_width) continue;
                peak = std::max(peak, height);
                if (p.reached[(size_t)z * (size_t)p.world.w + (size_t)x]) climbed = height;
            }
        }
        CHECK_GE(peak, 150.0f);
        CHECK_LE(peak, 220.0f);
        CHECK_GE(climbed, peak - 15.0f);
    }
}

TEST(mundo, crateras_de_todos_os_tamanhos) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const Planet& p = planet(seed);
        auto depth = [&](const worldgen::Crater& crater) {
            float rim = 0.0f, lowest = 1e9f;
            for (int k = 0; k < 48; ++k) {
                const float angle = (float)k * 0.1309f;
                float top = -1e9f;
                for (float r = 0.8f; r <= 1.25f; r += 0.05f)
                    top = std::max(top, p.meters(p.tile({crater.center.x + std::cos(angle) * crater.radius * r, crater.center.z + std::sin(angle) * crater.radius * r})));
                rim += top / 48.0f;
                for (float r = 0.0f; r <= 0.5f; r += 0.1f)
                    lowest = std::min(lowest, p.meters(p.tile({crater.center.x + std::cos(angle) * crater.radius * r, crater.center.z + std::sin(angle) * crater.radius * r})));
            }
            return rim - lowest;
        };
        CHECK_GE(p.layout.great_crater.radius, 140.0f);
        CHECK_GE(depth(p.layout.great_crater), 35.0f);
        const auto visible = std::count_if(p.layout.craters.begin(), p.layout.craters.end(), [&](const worldgen::Crater& crater) {
            return depth(crater) >= crater.radius * 0.12f;
        });
        CHECK_GE(visible, 8);
        CHECK_LE((int)p.layout.craters.size(), 14);
        // O ninho de criaturas pede uma cratera que caiba quatro deles.
        CHECK_GE(std::max_element(p.layout.craters.begin(), p.layout.craters.end(), [](const auto& a, const auto& b) { return a.radius < b.radius; })->radius, 40.0f);
    }
}

TEST(mundo, vulcao_longe_da_base_com_caldeira_e_rios_de_lava) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const Planet& p = planet(seed);
        const Tile center = p.tile(p.layout.volcano.center);
        CHECK_GE(measure::distance(center, p.base), 400.0f);
        CHECK(p.world.get_ground(center.x, center.z) == Block::Lava);

        int rivers = 0;
        float nearest = 1e9f, rim = 0.0f;
        for (const auto& patch : measure::patches(p.world, [&](size_t i) { return p.world.ground[i] == Block::Lava; })) {
            nearest = std::min(nearest, measure::nearest_distance(patch, p.base));
            float reach = 0.0f;
            for (const Tile tile : patch) reach = std::max(reach, measure::distance(tile, patch.front()));
            rivers += reach >= 120.0f;
        }
        for (int angle = 0; angle < 64; ++angle) {
            const float reach = p.layout.volcano.caldera * 3.0f;
            rim = std::max(rim, p.meters({center.x + (int)(std::cos((float)angle * 0.0982f) * reach), center.z + (int)(std::sin((float)angle * 0.0982f) * reach)}));
        }
        CHECK_GE(rivers, 2);
        CHECK_GE(nearest, 150.0f);
        CHECK_GE(rim - p.meters(center), 8.0f);
        CHECK_GE(rim - p.plain(), 90.0f);
    }
}

TEST(mundo, lagos_em_cota_unica_e_um_grande_perto_da_base) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const Planet& p = planet(seed);
        const std::vector<measure::Basin> basins = measure::basins(p.world);
        const auto lakes = std::count_if(basins.begin(), basins.end(), [](const measure::Basin& basin) { return basin.tiles >= 1000; });
        CHECK_GE(lakes, 3);
        CHECK_LE(lakes, 5);
        CHECK(std::all_of(basins.begin(), basins.end(), [](const measure::Basin& basin) { return basin.level; }));
        CHECK(std::any_of(basins.begin(), basins.end(), [&](const measure::Basin& basin) {
            const float away = measure::distance(basin.center, p.base);
            return basin.width >= 120.0f && away >= 500.0f && away <= 900.0f;
        }));
    }
}

// Duna de verdade: o lado do vento sobe devagar, o outro cai no angulo de repouso da areia.
TEST(mundo, dunas_sao_assimetricas) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const Planet& p = planet(seed);
        const Tile center = p.tile(p.layout.dunes.center);
        const int half_x = (int)(p.layout.dunes.half_x * 0.6f), half_z = (int)(p.layout.dunes.half_z * 0.6f);
        // Encosta ingreme so' existe voltada para sotavento: somadas, as direcoes delas nao se anulam.
        float sum_x = 0.0f, sum_z = 0.0f, total = 0.0f;
        for (int z = center.z - half_z; z <= center.z + half_z; ++z) {
            for (int x = center.x - half_x; x <= center.x + half_x; ++x) {
                if (p.world.get_ground(x, z) != Block::Sand) continue;
                const float dx = measure::meters(p.world, x + 1, z) - measure::meters(p.world, x - 1, z);
                const float dz = measure::meters(p.world, x, z + 1) - measure::meters(p.world, x, z - 1);
                const float length = std::hypot(dx, dz);
                if (length < 0.9f) continue;   // ~24 graus
                sum_x += dx / length;
                sum_z += dz / length;
                total += 1.0f;
            }
        }
        REQUIRE(total > 500.0f);
        CHECK_GE(std::hypot(sum_x, sum_z) / total, 0.7f);
    }
}

TEST(mundo, neve_se_concentra_no_lado_frio) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const Planet& p = planet(seed);
        int cold = 0, warm = 0;
        for (int z = 0; z < p.world.h; ++z)
            for (int x = 0; x < p.world.w; ++x)
                if (p.world.get_ground(x, z) == Block::Snow) ++((z < p.world.h / 2) != p.layout.flip_z ? cold : warm);
        CHECK_GE((float)cold, 0.02f * (float)(p.world.w * p.world.h));
        CHECK_GE(cold, warm * 3);
    }
}

TEST(mundo, tres_areas_planas_para_os_farois) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        CHECK_GE((int)measure::flat_areas(planet(seed).world, planet(seed).reached, 30, 3.0f, 600.0f).size(), 3);
    }
}

// ---- O que se encontra no chao ----

TEST(mundo, minerio_vem_em_veios) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const World& world = planet(seed).world;
        size_t columns = 0, veins = 0, sized = 0;
        for (Block ore : {Block::Iron, Block::Copper, Block::Coal, Block::Crystal, Block::Metal}) {
            for (const auto& vein : measure::patches(world, [&](size_t i) { return world.tiles[i] == ore; })) {
                columns += vein.size();
                ++veins;
                sized += vein.size() >= 5 && vein.size() <= 20;
            }
        }
        CHECK_NEAR(100.0f * (float)columns / (float)world.tiles.size(), 0.5f, 0.1f);
        CHECK_GE((float)sized / (float)veins, 0.9f);   // dois podem se encostar
    }
}

TEST(mundo, primeiros_minutos_tem_minerio_e_gelo_por_perto) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const Planet& p = planet(seed);
        auto veins = [&](Block ore) { return measure::veins_near(p.world, p.reached, ore, p.base, 200.0f); };
        CHECK_GE(veins(Block::Iron), 3);
        CHECK_GE(veins(Block::Copper), 2);
        CHECK_GE(veins(Block::Coal), 2);
        CHECK_GE(veins(Block::Crystal), 1);
        const auto ice = measure::patches(p.world, [&](size_t i) { return p.world.ground[i] == Block::Ice && p.reached[i]; });
        CHECK(std::any_of(ice.begin(), ice.end(), [&](const auto& patch) { return patch.size() >= 40 && measure::nearest_distance(patch, p.base) <= 200.0f; }));
    }
}

TEST(mundo, oito_destrocos_com_premio_em_lugar_plano) {
    for (unsigned seed : kSeeds) {
        CASE("semente " << seed);
        const Planet& p = planet(seed);
        int wrecks = 0;
        for (int z = 0; z < p.world.h; ++z) {
            for (int x = 0; x < p.world.w; ++x) {
                if (p.world.get(x, z) != Block::Components) continue;   // um por destroco
                ++wrecks;
                const Tile center = {x - 1, z - 1};
                CHECK(p.world.get(center.x + 2, center.z) == Block::Crystal && p.world.get(center.x - 2, center.z) == Block::Crystal);
                CHECK(p.world.get(center.x, center.z + 2) == Block::Metal && p.world.get(center.x, center.z - 2) == Block::Metal);
                CHECK(is_base_structure(p.world.get(center.x, center.z)));
                CHECK(p.reached[(size_t)center.z * (size_t)p.world.w + (size_t)center.x]);
                for (int dz = -3; dz <= 3; ++dz)
                    for (int dx = -3; dx <= 3; ++dx) CHECK_NEAR(p.meters({center.x + dx, center.z + dz}), p.meters(center), 1.5f);
            }
        }
        CHECK_EQ(wrecks, 8);
    }
}

// ---- Compatibilidade ----

// O carregamento cortava tudo em 256 passos (64 m): a serra e a propria planicie voltariam achatadas.
TEST(mundo, salvar_e_carregar_preserva_montanha_alta_e_mundo_antigo) {
    World hills(1024, 768, 7, false);
    std::fill(hills.heightmap.begin(), hills.heightmap.end(), (int16_t)40);
    hills.sea_level = 20;
    for (int x = 0; x < hills.w; ++x) {
        hills.set_height(x, 10, (int16_t)(x % 257));             // toda altura que um mundo antigo podia ter
        hills.set_height(x, 11, (int16_t)(257 + x * 3));         // as novas
        hills.set_height(x, 12, (int16_t)kMaxTerrainUnits);
    }
    start_world_from_copy(hills);
    const std::vector<int16_t> before = g_world->heightmap;
    const std::string path = test_data_dir() + "alturas.tf3d";
    REQUIRE(save_game(path.c_str()));
    delete g_world;
    g_world = nullptr;
    session_state_restore();
    REQUIRE(load_game(path.c_str()));
    CHECK(g_world->heightmap == before);
}

TEST(mundo, config_de_terreno_de_versao_antiga_e_ignorado) {
    const std::string path = user_data_dir() + "terrain_config.json";
    std::ofstream(path) << "{ \"macro_scale\": 0.00045, \"max_height\": 160.0, \"thermal_erosion_passes\": 4, "
                           "\"volcano_seed_count\": 7, \"crater_depth\": 0.14 }";
    const TerrainConfig before = g_terrain_cfg;
    reload_terrain_config(false);
    const TerrainConfig loaded = g_terrain_cfg;
    g_terrain_cfg = before;
    std::remove(path.c_str());

    const TerrainConfig defaults;
    CHECK_EQ(loaded.mountain_height, defaults.mountain_height);
    CHECK_EQ(loaded.volcano_height, defaults.volcano_height);
    CHECK_EQ(loaded.canyon_depth, defaults.canyon_depth);
    CHECK_EQ(loaded.ore_coverage, defaults.ore_coverage);
}
