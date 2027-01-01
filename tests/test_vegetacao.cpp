// Vegetacao: onde nasce, quando cresce e o que continua sendo recurso. Nada aqui abre janela.

#include "test_framework.h"

#include "campaign/campaign.h"
#include "game_state.h"
#include "items_particles.h"
#include "player_physics.h"
#include "save_data.h"
#include "modules_building.h"
#include "terrain/plant_draw.h"
#include "terrain/plants.h"
#include "terrain/rocks.h"
#include "terrain_surface.h"
#include "vegetation.h"
#include "vehicle/rover.h"
#include "world.h"
#include "world_slots.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>

extern int g_base_x, g_base_y;

using namespace terrain;

namespace {

constexpr int kSize = 6*kBlockTiles;

// Planicie na altura da base, um lago, um rio de lava, um paredao e um modulo.
World make_world(unsigned seed = 1) {
    World world(kSize, kSize, seed, false);
    for (int z = 0; z < kSize; ++z) {
        for (int x = 0; x < kSize; ++x) {
            const bool lake = std::hypot((float)x - 50.0f, (float)z - 50.0f) < 18.0f;
            world.set_height(x, z, (int16_t)(lake ? 364 : x > 150 ? 372 + 8*(x - 150) : 372));
            world.set_ground(x, z, lake ? Block::Water : z > 170 ? Block::Sand : Block::Dirt);
        }
    }
    for (int z = 100; z < 104; ++z)
        for (int x = 20; x < 90; ++x) world.set_ground(x, z, Block::Lava);
    world.set(120, 60, Block::Greenhouse);
    world.set(124, 60, Block::Iron);
    return world;
}

Plants plants_of(const World& world, int bx, int bz, bool wild = true, const std::vector<KeepClear>& keep_clear = {}) {
    const Region region(world, bx, bz);
    return build_plants(region, build_fine_ground(region), keep_clear, wild);
}

template <class Visit>
void each_plant(const World& world, const std::vector<KeepClear>& keep_clear, const Visit& visit) {
    for (int bz = 0; bz < world.h/kBlockTiles; ++bz) {
        for (int bx = 0; bx < world.w/kBlockTiles; ++bx) {
            const Plants plants = plants_of(world, bx, bz, true, keep_clear);
            for (const auto* list : {&plants.carpet, &plants.loose})
                for (const PlantSpot& spot : *list) visit(spot);
        }
    }
}

bool same(const std::vector<PlantSpot>& a, const std::vector<PlantSpot>& b) {
    return a.size() == b.size() && (a.empty() || std::memcmp(a.data(), b.data(), a.size()*sizeof(PlantSpot)) == 0);
}

const World& real_world() {
    static const std::unique_ptr<World> world = std::make_unique<World>(kWorldWidth, kWorldHeight, 42u);
    return *world;
}

void start_real_game() {
    const World& generated = real_world();
    start_world_from_copy(generated);
}

void set_climate(float temperature, float atmosphere) {
    g_temperature = temperature;
    g_atmosphere = atmosphere;
    g_co2_level = 100.0f;
    recompute_terraform_score(*g_world);
    update_phase();
}

}  // namespace

// Exigencia do dono: nenhuma materia organica antes da terraformacao.
TEST(vegetacao, nada_brota_antes_da_fase_habitavel) {
    for (const TerraPhase phase : {TerraPhase::Frozen, TerraPhase::Warming, TerraPhase::Thawing})
        CHECK_EQ(vegetation::target_for(phase, 80.0f, 100.0f), 0.0f);
    CHECK(vegetation::target_for(TerraPhase::Habitable, 15.0f, 60.0f) > 0.0f);

    start_real_game();
    vegetation::update(1.0f);
    CHECK(!vegetation::growth().any());
    CHECK_EQ(vegetation::growth_at(vegetation::growth(), g_player.pos.x, g_player.pos.y), 0.0f);
    set_climate(14.9f, 100.0f);
    for (int i = 0; i < 100; ++i) vegetation::update(1.0f);
    CHECK(!vegetation::growth().any());
}

TEST(vegetacao, crescimento_do_planeta_e_gradual) {
    start_real_game();
    vegetation::update(0.0f);
    set_climate(30.0f, 100.0f);
    REQUIRE(g_phase == TerraPhase::Terraformed);
    float before = 0.0f;
    for (int second = 0; second < 60; ++second) {
        vegetation::update(1.0f);
        const float now = vegetation::growth().planet;
        CHECK(now > before);
        CHECK_LE(now - before, 0.02f);
        before = now;
    }
    CHECK_LE(before, 0.6f);
    for (int second = 0; second < 90; ++second) vegetation::update(1.0f);
    CHECK_NEAR(vegetation::growth().planet, 1.0f, 0.001f);

    // Quem carrega um mundo ja' verde o encontra verde, e o mundo seguinte nao herda nada.
    set_climate(16.0f, 62.0f);
    start_world_from_copy(real_world());
    CHECK_EQ(vegetation::growth().planet, vegetation::target_for(g_phase, g_temperature, g_atmosphere));
    start_world_from_copy(real_world());
    set_climate(16.0f, 62.0f);
    REQUIRE(vegetation::target_for(g_phase, g_temperature, g_atmosphere) > 0.0f);
    CHECK_EQ(vegetation::growth().planet, vegetation::target_for(g_phase, g_temperature, g_atmosphere));
}

TEST(vegetacao, sobe_com_o_clima_sem_voltar_atras) {
    float before = 0.0f;
    for (int i = 0; i <= 20; ++i) {
        const float now = vegetation::target_for(TerraPhase::Habitable, 15.0f + 0.4f*(float)i, 60.0f + (float)i);
        CHECK_GE(now, before);
        before = now;
    }
    CHECK_LE(before, vegetation::target_for(TerraPhase::Terraformed, 22.0f, 80.0f));
    CHECK_NEAR(vegetation::target_for(TerraPhase::Terraformed, 30.0f, 100.0f), 1.0f, 0.001f);
}

// Musgo, capim, samambaia, arbusto e arvore: cada um comeca depois do anterior.
TEST(vegetacao, musgo_vem_primeiro_e_arvore_por_ultimo) {
    float first[kPlantCount];
    std::fill(std::begin(first), std::end(first), 2.0f);
    int adults = 0;
    each_plant(make_world(), {}, [&](const PlantSpot& s) {
        const float born = (float)s.born/255.0f;
        first[(size_t)s.plant] = std::min(first[(size_t)s.plant], born);
        adults += born <= 0.0f || born + plant_kind(s.plant).span > 1.0f;
    });
    auto earliest = [&](std::initializer_list<Plant> plants) {
        float out = 2.0f;
        for (const Plant p : plants) out = std::min(out, first[(size_t)p]);
        return out;
    };
    const float moss = earliest({Plant::Moss, Plant::Lichen}), grass = earliest({Plant::GrassFine, Plant::GrassLow, Plant::GrassTall});
    const float fern = earliest({Plant::Fern, Plant::FernOpen}), shrub = earliest({Plant::Shrub, Plant::ShrubSlim});
    const float tree = earliest({Plant::Tree, Plant::TreeSlim, Plant::TreeSmall});
    CHECK(moss < grass);
    CHECK(grass < fern);
    CHECK(fern < shrub);
    CHECK(shrub < tree);
    CHECK_LE(tree, 1.0f);
    CHECK_EQ(adults, 0);            // todas brotam, e todas chegam ao tamanho adulto
}

TEST(vegetacao, nunca_em_agua_funda_lava_modulo_ou_paredao) {
    for (unsigned seed : {1u, 42u}) {
        CASE("semente " << seed);
        const World world = make_world(seed);
        int total = 0, deep = 0, wet = 0, lava = 0, module = 0, cliff = 0, floating = 0, shore = 0;
        each_plant(world, {}, [&](const PlantSpot& s) {
            ++total;
            const int tx = (int)std::floor(s.x + 0.5f), tz = (int)std::floor(s.z + 0.5f);
            const bool reed = s.plant == Plant::Cattail || s.plant == Plant::Rush;
            const float soil = terrain_surface_y(world, s.x, s.z);
            float level = 0.0f;
            const float depth = terrain_water_level(world, s.x, s.z, level) ? level - soil : -1.0f;
            shore += reed;
            deep += depth > 0.4f;
            wet += !reed && depth > 0.0f;
            const float steep = terrain_surface_normal(world, s.x, s.z).y;
            cliff += steep < 0.64f;                                     // uns 50 graus
            floating += s.y > soil + 0.01f || s.y < soil - 0.2f;
            for (int dz = -1; dz <= 1; ++dz) {
                for (int dx = -1; dx <= 1; ++dx) {
                    lava += world.get_ground(tx + dx, tz + dz) == Block::Lava;
                    module += world.get(tx + dx, tz + dz) == Block::Greenhouse;
                }
            }
        });
        CHECK(total > 10000);
        CHECK(shore > 20);
        CHECK_EQ(deep, 0);
        CHECK_EQ(wet, 0);
        CHECK_EQ(lava, 0);
        CHECK_EQ(module, 0);
        CHECK_EQ(cliff, 0);
        CHECK_EQ(floating, 0);
    }
}

// Altura da rocha de afloramento acima do ponto, tirada da malha que se desenha; negativa = nao ha' rocha ali.
struct RockCover {
    explicit RockCover(const Outcrops& rock) : m_rock(rock) {}
    float above(const PlantSpot& s) const {
        float best = -1.0f;
        for (size_t t = 0; t + 2 < m_rock.indices.size(); t += 3) {
            const RockVertex &a = m_rock.vertices[m_rock.indices[t]], &b = m_rock.vertices[m_rock.indices[t + 1]], &c = m_rock.vertices[m_rock.indices[t + 2]];
            if (s.x < std::min({a.x, b.x, c.x}) || s.x > std::max({a.x, b.x, c.x}) || s.z < std::min({a.z, b.z, c.z}) || s.z > std::max({a.z, b.z, c.z})) continue;
            const float d = (b.z - c.z)*(a.x - c.x) + (c.x - b.x)*(a.z - c.z);
            if (std::fabs(d) < 1e-6f) continue;
            const float u = ((b.z - c.z)*(s.x - c.x) + (c.x - b.x)*(s.z - c.z))/d, v = ((c.z - a.z)*(s.x - c.x) + (a.x - c.x)*(s.z - c.z))/d;
            if (u >= 0.0f && v >= 0.0f && u + v <= 1.0f) best = std::max(best, u*a.y + v*b.y + (1.0f - u - v)*c.y - s.y);
        }
        return best;
    }
private:
    const Outcrops& m_rock;
};

TEST(vegetacao, nada_atravessa_afloramento_nem_pedra) {
    start_real_game();
    int blocks = 0, on_rock = 0, on_stone = 0, plants_seen = 0;
    for (int bz = 1; bz < g_world->h/kBlockTiles - 1 && blocks < 60; ++bz) {
        for (int bx = 1 + bz%3; bx < g_world->w/kBlockTiles - 1 && blocks < 60; bx += 3) {
            const Region region(*g_world, bx, bz);
            const Outcrops rock = build_outcrops(region);
            if (rock.indices.empty()) continue;
            const Plants plants = build_plants(region, build_fine_ground(region), {}, true);
            if (plants.carpet.size() < 200) continue;
            ++blocks;
            const RockCover cover(rock);
            const std::vector<Stone> stones = build_stones(region, 2);
            for (const auto* list : {&plants.carpet, &plants.loose}) {
                for (const PlantSpot& s : *list) {
                    ++plants_seen;
                    on_rock += cover.above(s) > 0.02f;
                    on_stone += std::any_of(stones.begin(), stones.end(), [&](const Stone& stone) { return std::hypot(stone.x - s.x, stone.z - s.z) < 0.8f*stone_radius(stone); });
                }
            }
        }
    }
    CHECK(blocks > 10);
    CHECK(plants_seen > 5000);
    CHECK_EQ(on_rock, 0);
    CHECK_EQ(on_stone, 0);
}

// Os discos em que o jogador esbarra, as vagas de obra e a vaga do rover.
TEST(vegetacao, objetos_da_campanha_vagas_e_rover_ficam_livres) {
    start_real_game();
    campaign::start_new_game();
    campaign::jump_to(5, 0);                    // o rover e' entregue depois da missao 3
    rover::update(*g_world, 1.0f/60.0f, false);
    struct Disc { float x, z, radius; };
    std::vector<Disc> discs;
    for (const campaign::Obstacle& o : campaign::obstacles()) discs.push_back({o.x, o.z, o.radius + 0.4f});
    for (int i = 0; i < campaign::kSiteCount; ++i) {
        const campaign::Site site = (campaign::Site)i;
        const bool feature = site == campaign::Site::Volcano || site == campaign::Site::Ice || site == campaign::Site::FrozenLake;     // terreno, nao objeto
        if (campaign::site(site).valid() && !feature) discs.push_back({(float)campaign::site(site).x, (float)campaign::site(site).z, 1.0f});
    }
    CHECK(discs.size() > 15);
    REQUIRE(rover::state().placed);
    discs.push_back({rover::state().pose.position.x, rover::state().pose.position.z, 3.0f});
    for (const BuildSlotInfo& slot : g_build_slots) discs.push_back({(float)slot.x, (float)slot.y, 2.0f});

    const std::vector<KeepClear> zones = vegetation::keep_clear();
    int inside = 0, bare = 0;
    for (const Disc& disc : discs) {
        CASE("em " << disc.x << ", " << disc.z);
        int here = 0;
        for (int bz = (int)(disc.z - disc.radius)/kBlockTiles; bz <= (int)(disc.z + disc.radius)/kBlockTiles; ++bz) {
            for (int bx = (int)(disc.x - disc.radius)/kBlockTiles; bx <= (int)(disc.x + disc.radius)/kBlockTiles; ++bx) {
                const Plants plants = plants_of(*g_world, bx, bz, true, zones), open = plants_of(*g_world, bx, bz, true);
                for (const auto* list : {&plants.carpet, &plants.loose})
                    for (const PlantSpot& s : *list) here += std::hypot(s.x - disc.x, s.z - disc.z) < disc.radius;
                for (const auto* list : {&open.carpet, &open.loose})
                    for (const PlantSpot& s : *list) bare += std::hypot(s.x - disc.x, s.z - disc.z) < disc.radius;
            }
        }
        CHECK_EQ(here, 0);
        inside += here;
    }
    CHECK_EQ(inside, 0);
    CHECK_GE(bare, 100);                        // sem as zonas, ali nasceria planta
}

// Folha na agua sai do centro da coluna: remontar o bloco nao pode tomar a que ja' estava por uma nova.
TEST(vegetacao, folha_na_agua_nao_rebrota_ao_remontar) {
    World world = make_world();
    for (int x = 44; x < 57; ++x) world.set(x, 50, Block::Leaves);
    const std::vector<PlantSpot> old = plants_of(world, 1, 1, false).blocks;
    REQUIRE(old.size() == 13);
    const std::vector<double> born(old.size(), 3.0);
    // Uma some e outra nasce: as que ficam guardam a hora.
    world.set(44, 50, Block::Air);
    world.set(57, 50, Block::Leaves);
    const std::vector<PlantSpot> now = plants_of(world, 1, 1, false).blocks;
    REQUIRE(now.size() == 13);
    const std::vector<double> since = sprout_times(old, born, now, 20.0);
    CHECK_EQ(std::count(since.begin(), since.end(), 20.0), 1);
}

TEST(vegetacao, base_e_caminho_das_portas_ficam_livres) {
    start_real_game();
    const std::vector<KeepClear> zones = vegetation::keep_clear();
    int inside = 0, on_path = 0, around = 0;
    for (int bz = g_base_y/kBlockTiles - 3; bz <= g_base_y/kBlockTiles + 3; ++bz) {
        for (int bx = g_base_x/kBlockTiles - 3; bx <= g_base_x/kBlockTiles + 3; ++bx) {
            const Plants plants = plants_of(*g_world, bx, bz, true, zones);
            for (const auto* list : {&plants.carpet, &plants.loose}) {
                for (const PlantSpot& s : *list) {
                    const float dx = s.x - (float)g_base_x, dz = s.z - (float)g_base_y;
                    ++around;
                    inside += std::hypot(dx, dz) < 46.0f;
                    on_path += std::fabs(dx) < 3.0f && dz > 0.0f && dz < 56.0f;     // a eclusa principal abre para +z
                }
            }
        }
    }
    CHECK_EQ(inside, 0);
    CHECK_EQ(on_path, 0);
    CHECK(around > 1000);
}

TEST(vegetacao, mesma_semente_mesmas_plantas) {
    const World a = make_world(7), b = make_world(7), other = make_world(8);
    bool equal = true, differs = false;
    for (int block = 0; block < 36; ++block) {
        const Plants p = plants_of(a, block%6, block/6), q = plants_of(b, block%6, block/6), r = plants_of(other, block%6, block/6);
        equal &= same(p.carpet, q.carpet) && same(p.loose, q.loose);
        differs |= !same(p.carpet, r.carpet);
    }
    CHECK(equal);
    CHECK(differs);
}

// Mexer numa coluna nao muda as plantas de longe: nada salta quando o jogador cava.
TEST(vegetacao, cavar_so_mexe_nas_plantas_em_volta) {
    World world = make_world();
    const Plants before = plants_of(world, 4, 3);
    world.set_height(140, 110, 368);
    const Plants after = plants_of(world, 4, 3);
    auto far_away = [](const std::vector<PlantSpot>& all) {
        std::vector<PlantSpot> out;
        for (const PlantSpot& s : all)
            if (std::hypot(s.x - 140.0f, s.z - 110.0f) > 9.0f) out.push_back(s);
        return out;
    };
    CHECK(same(far_away(before.carpet), far_away(after.carpet)));
    CHECK(same(far_away(before.loose), far_away(after.loose)));
}

// O recurso do jogador: a folha e' desenhada na celula dela, em qualquer fase, e some quando e' colhida.
TEST(vegetacao, folha_vira_arbusto_na_celula_e_da_materia_organica) {
    World world = make_world();
    world.set(100, 60, Block::Leaves);
    world.set(50, 50, Block::Leaves);           // sobre a agua, como em saves antigos
    world.set(98, 62, Block::Wood);
    for (const bool wild : {false, true}) {
        const Plants plants = plants_of(world, 3, 1, wild);
        const auto bush = std::find_if(plants.blocks.begin(), plants.blocks.end(), [](const PlantSpot& s) { return s.plant == Plant::Harvest; });
        REQUIRE(bush != plants.blocks.end());
        CHECK_EQ(bush->x, 100.0f);
        CHECK_EQ(bush->z, 60.0f);
        CHECK_EQ((int)bush->born, 0);
        CHECK_NEAR(bush->y, terrain_surface_y(world, 100.0f, 60.0f), 0.001f);
        CHECK_EQ(wild, !plants.carpet.empty());
        const auto log = std::find_if(plants.blocks.begin(), plants.blocks.end(), [](const PlantSpot& s) { return s.plant == Plant::Log; });
        CHECK(log != plants.blocks.end());      // madeira sem folhagem em volta e' tora, nao arvore
    }
    const Plants lake = plants_of(world, 1, 1, false);
    REQUIRE(lake.blocks.size() == 1);
    CHECK(lake.blocks[0].plant == Plant::Lily);
    float level = 0.0f;
    REQUIRE(terrain_water_level(world, 50.0f, 50.0f, level));
    CHECK_NEAR(lake.blocks[0].y, level, 0.001f);

    CHECK(drop_item_for_block(Block::Leaves) == Block::Organic);
    world.set(100, 60, Block::Air);
    const Plants after = plants_of(world, 3, 1, false);
    CHECK_EQ(std::count_if(after.blocks.begin(), after.blocks.end(), [](const PlantSpot& s) { return s.plant == Plant::Harvest; }), 0);
}

TEST(vegetacao, arvore_nao_espalha_folha_sobre_agua_nem_lava) {
    start_real_game();
    set_climate(30.0f, 100.0f);
    World& world = *g_world;
    const int x = g_base_x + 120, z = g_base_y;
    for (int dz = -3; dz <= 3; ++dz) {
        for (int dx = -3; dx <= 3; ++dx) {
            world.set(x + dx, z + dz, Block::Air);
            world.set_ground(x + dx, z + dz, dx > 0 ? Block::Water : dz > 0 ? Block::Lava : Block::Grass);
        }
    }
    try_spawn_tree(world, x, z);
    REQUIRE(world.get(x, z) == Block::Wood);
    int leaves = 0, misplaced = 0;
    for (int dz = -3; dz <= 3; ++dz) {
        for (int dx = -3; dx <= 3; ++dx) {
            if (world.get(x + dx, z + dz) != Block::Leaves) continue;
            ++leaves;
            misplaced += world.get_ground(x + dx, z + dz) != Block::Grass;
        }
    }
    CHECK(leaves > 4);
    CHECK_EQ(misplaced, 0);
}

// Missao 12: a vegetacao comeca em volta dos farois.
TEST(vegetacao, farol_faz_brotar_em_volta_com_raio_que_cresce) {
    start_real_game();
    vegetation::update(0.0f);
    const Vec2 center{1000.0f, 700.0f};
    vegetation::spread_from(1, center, 80.0f, 60.0f);
    auto at = [&](float away) { return vegetation::growth_at(vegetation::growth(), center.x + away, center.y); };
    auto edge = [&] {
        float reach = 0.0f;
        while (reach < 200.0f && at(reach) > 0.0f) reach += 0.1f;
        return reach;
    };
    CHECK_EQ(edge(), 0.0f);
    float before = 0.0f;
    for (int step = 0; step < 12; ++step) {
        for (int i = 0; i < 50; ++i) vegetation::update(0.1f);
        CHECK(edge() > before);
        before = edge();
        CHECK_GE(at(0.0f), at(20.0f));
        CHECK_GE(at(20.0f), at(60.0f));
    }
    for (int i = 0; i < 60; ++i) vegetation::update(1.0f);
    CHECK_NEAR(edge(), 80.0f, 1.5f);
    CHECK_NEAR(at(0.0f), 1.0f, 0.001f);
    CHECK_EQ(at(90.0f), 0.0f);
    CHECK_EQ(vegetation::growth().planet, 0.0f);        // o resto do planeta continua como estava

    // Carregar no meio: a campanha chama de novo com o tempo que ja' passou.
    vegetation::spread_from(0, {2000.0f, 700.0f}, 80.0f, 60.0f, 60.0f);
    CHECK_NEAR(vegetation::growth_at(vegetation::growth(), 2000.0f, 700.0f), 1.0f, 0.001f);
    vegetation::clear_patch(0);
    CHECK_EQ(vegetation::growth_at(vegetation::growth(), 2000.0f, 700.0f), 0.0f);

    start_world_from_copy(real_world());
    CHECK(!vegetation::growth().any());
}

// O que a campanha chama a cada quadro, so' com o progresso dela: aceso agora cresce, aceso no save ja' esta' pronto.
TEST(vegetacao, farol_da_campanha_sai_do_progresso) {
    start_real_game();
    vegetation::update(0.0f);
    const Vec2 at{1000.0f, 700.0f};
    auto center = [&] { return vegetation::growth_at(vegetation::growth(), at.x, at.y); };
    vegetation::beacon(0, at, false);
    CHECK_EQ(center(), 0.0f);
    float before = 0.0f;
    for (int second = 0; second < (int)vegetation::kBeaconSeconds; ++second) {
        vegetation::beacon(0, at, true);
        vegetation::update(1.0f);
        CHECK_GE(center(), before);
        before = center();
    }
    CHECK_NEAR(center(), 1.0f, 0.001f);
    CHECK(vegetation::growth_at(vegetation::growth(), at.x + 0.6f*vegetation::kBeaconRadius, at.y) > 0.3f);
    CHECK_EQ(vegetation::growth_at(vegetation::growth(), at.x + 1.05f*vegetation::kBeaconRadius, at.y), 0.0f);

    start_world_from_copy(real_world());
    vegetation::beacon(0, at, true);
    CHECK_NEAR(center(), 1.0f, 0.001f);
    vegetation::beacon(0, at, false);
    CHECK_EQ(center(), 0.0f);
    vegetation::beacon(-1, at, true);
    vegetation::beacon(vegetation::kMaxPatches, at, true);
    CHECK_EQ(center(), 0.0f);
}
