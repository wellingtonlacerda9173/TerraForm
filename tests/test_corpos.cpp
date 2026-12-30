// Corpos rigidos (src/physics/) e objetos soltos: o chao da fisica e' o chao que se ve, muda junto com ele, e a
// mesma entrada da' sempre o mesmo resultado.

#include "test_framework.h"

#include "loose_objects.h"
#include "physics/simulation.h"
#include "player_physics.h"
#include "terrain_surface.h"
#include "world.h"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <random>
#include <vector>

using namespace physics;

namespace {

constexpr int kSize = 128, kMid = kSize / 2, kFloorUnits = 40;
constexpr float kFloor = kFloorUnits * kHeightScale;

void fill(int x0, int z0, int x1, int z1, Block ground, int units) {
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            g_world->set_ground(x, z, ground);
            g_world->set_height(x, z, (int16_t)units);
        }
}

void make_plain() {
    delete g_world;
    g_world = new World(kSize, kSize, 1, false);
    fill(0, 0, kSize - 1, kSize - 1, Block::Dirt, kFloorUnits);
    g_player = Player{};
    g_player.pos = {(float)kMid, (float)kMid};
    g_player.pos_y = kFloor;
    prepare(*g_world);
}

void make_hills() {
    make_plain();
    std::mt19937 random(5);
    for (int z = 0; z < kSize; ++z)
        for (int x = 0; x < kSize; ++x)
            g_world->set_height(x, z, (int16_t)(kFloorUnits + std::lround(11.0f * std::sin(x * 0.13f) * std::cos(z * 0.09f) + 4.0f * std::sin((x + z) * 0.31f))));
    const Block kinds[] = {Block::Water, Block::Ice, Block::Lava, Block::Sand};
    for (int i = 0; i < 24; ++i) {
        const int x = 2 + (int)(random() % 110), z = 2 + (int)(random() % 110);
        fill(x, z, x + (int)(random() % 9), z + (int)(random() % 9), kinds[i % 4], kFloorUnits - 10 + (int)(random() % 20));
    }
    for (int i = 0; i < 40; ++i) g_world->stack_push(2 + (int)(random() % 120), 2 + (int)(random() % 120), Block::Stone);
}

void run(float seconds) {
    for (int i = 0; i < (int)std::lround(seconds / kStep); ++i) update(*g_world, kStep);
}

float ray_down(float x, float z) {
    RayHit hit;
    return raycast({x, 400.0f, z}, {x, -400.0f, z}, hit) ? hit.point.y : -999.0f;
}

Body crate(float x, float y, float z, float half = 0.4f, float mass = 40.0f) {
    BodyDef def;
    def.shape.half = {half, half, half};
    def.pose.position = {x, y, z};
    def.mass = mass;
    return create(def);
}

}  // namespace

TEST(corpos, chao_da_fisica_e_o_chao_que_se_ve) {
    make_hills();
    require_ground(*g_world, {(float)kMid, 0.0f, (float)kMid}, 60.0f);
    std::mt19937 random(9);
    float worst = 0.0f;
    int solid = 0;
    for (int i = 0; i < 6000; ++i) {
        const float x = 6.0f + 116.0f * (float)(random() % 10000) / 10000.0f, z = 6.0f + 116.0f * (float)(random() % 10000) / 10000.0f;
        const int tx = world_to_tile(x), tz = world_to_tile(z);
        const bool column = get_block_height(object_block_at(*g_world, tx, tz)) + (float)g_world->stack_height_at(tx, tz) > 0.0f;
        solid += column;
        const float expected = column ? terrain_support_y(*g_world, x, z) : terrain_surface_y(*g_world, x, z);
        worst = std::max(worst, std::fabs(ray_down(x, z) - expected));
    }
    CHECK_LE(worst, 0.02f);
    CHECK_GE(solid, 5);
}

TEST(corpos, chao_muda_quando_se_cava_e_quando_se_empilha) {
    make_plain();
    const Body box = crate((float)kMid, kFloor + 0.42f, (float)kMid);
    run(3.0f);
    CHECK(!awake(box));
    CHECK_NEAR(pose(box).position.y, kFloor + 0.4f, 0.02f);

    fill(kMid - 3, kMid - 3, kMid + 3, kMid + 3, Block::Dirt, kFloorUnits - 8);
    run(3.0f);
    CHECK_NEAR(pose(box).position.y, kFloor - 2.0f + 0.4f, 0.03f);      // acordou e caiu no buraco

    g_world->stack_push(kMid + 20, kMid, Block::Stone);
    require_ground(*g_world, {(float)kMid + 20.0f, 0.0f, (float)kMid}, 2.0f);
    CHECK_NEAR(ray_down((float)kMid + 20.0f, (float)kMid), terrain_support_y(*g_world, (float)kMid + 20.0f, (float)kMid), 0.02f);
}

TEST(corpos, escavacao_espalhada_pelos_quadros_nao_derruba_ninguem) {
    make_plain();
    g_player.pos = {100.0f, 100.0f};
    std::vector<Body> boxes;                // em volta da emenda de quatro blocos de relevo
    for (int i = 0; i < 4; ++i) boxes.push_back(crate((float)kMid + (i % 2 ? 1.5f : -1.5f), kFloor + 0.41f, (float)kMid + (i / 2 ? 1.5f : -1.5f)));
    run(3.0f);
    int most = 0;
    for (int depth = 1; depth <= 12; ++depth) {
        fill(kMid - 5, kMid - 5, kMid + 5, kMid + 5, Block::Dirt, kFloorUnits - depth);
        for (int i = 0; i < 12; ++i) {
            update(*g_world, kStep);
            most = std::max(most, stats().blocks_built);
            for (const Body box : boxes) {
                const Vec3 at = pose(box).position;
                CHECK_GE(at.y, terrain_surface_y(*g_world, at.x, at.z) + 0.2f);
            }
        }
    }
    CHECK_LE(most, 1);
    run(2.0f);
    for (const Body box : boxes) CHECK_NEAR(pose(box).position.y, kFloor - 3.0f + 0.4f, 0.05f);
}

TEST(corpos, bloco_que_muda_sempre_nao_segura_a_fila) {
    make_plain();
    require_ground(*g_world, {(float)kMid, 0.0f, (float)kMid}, 60.0f);
    g_world->set_height(100, 100, (int16_t)(kFloorUnits - 3));
    int waited = 0;
    while (std::fabs(ray_down(100.0f, 100.0f) - terrain_support_y(*g_world, 100.0f, 100.0f)) > 0.02f && waited < 300) {
        g_world->set_height(5, 5, (int16_t)(kFloorUnits - waited % 2));     // agua correndo longe dali
        update(*g_world, kStep);
        ++waited;
    }
    CHECK_LE(waited, 30);
}

TEST(corpos, mesma_entrada_mesmo_resultado) {
    std::vector<Pose> first;
    for (int time = 0; time < 2; ++time) {
        make_hills();
        std::vector<Body> pile;
        for (int i = 0; i < 24; ++i) {
            const float x = (float)kMid + 0.5f * (float)(i % 4), z = (float)kMid + 0.4f * (float)(i % 3);
            pile.push_back(crate(x, terrain_support_y(*g_world, x, z) + 1.0f + 0.9f * (float)i, z, 0.35f));
        }
        run(1.5f);
        explosion({(float)kMid, terrain_surface_y(*g_world, (float)kMid, (float)kMid), (float)kMid}, 6.0f, 400.0f);
        run(3.0f);
        for (size_t i = 0; i < pile.size(); ++i) {
            const Pose at = pose(pile[i]);
            if (time == 0) {
                first.push_back(at);
                continue;
            }
            CASE("caixa " << i);
            CHECK(at.position.x == first[i].position.x && at.position.y == first[i].position.y && at.position.z == first[i].position.z);
            CHECK(at.rotation.x == first[i].rotation.x && at.rotation.w == first[i].rotation.w);
        }
    }
}

TEST(corpos, trocar_de_mundo_nao_deixa_corpo_para_tras) {
    make_plain();
    const Body box = crate((float)kMid, kFloor + 3.0f, (float)kMid);
    run(0.2f);
    const uint32_t before = generation();
    CHECK(alive(box));
    make_plain();
    CHECK(generation() != before);
    CHECK(!alive(box));
    run(0.1f);
    CHECK_LE(stats().bodies_awake, 0);
}

// O numero de um corpo se repete no mundo seguinte: o objeto solto do mundo velho nao pode apagar o novo.
TEST(corpos, objeto_solto_do_mundo_velho_nao_mexe_no_novo) {
    make_plain();
    const Body stone = loose::spawn(loose::Kind::Rock, {(float)kMid, kFloor, (float)kMid}, 0.2f, 0.0f);
    REQUIRE(stone != kNone);
    make_plain();
    const Body box = crate((float)kMid, kFloor + 0.4f, (float)kMid);
    REQUIRE(box == stone);
    loose::clear_around((float)kMid, (float)kMid, 3.0f);
    CHECK(alive(box));
    make_plain();
    crate((float)kMid, kFloor + 0.4f, (float)kMid);
    CHECK(loose::spawn(loose::Kind::Rock, {(float)kMid + 6.0f, kFloor, (float)kMid}, 0.2f, 0.0f) != kNone);
    CHECK_EQ(loose::count(), 1);
}

TEST(corpos, objetos_soltos_nascem_aos_poucos) {
    make_plain();
    int before = 0, most = 0;
    for (int i = 0; i < 60; ++i) {
        loose::update(*g_world, kStep);
        most = std::max(most, loose::count() - before);
        before = loose::count();
    }
    CHECK(most > 0 && most <= loose::kMostBirths);
    CHECK_GE(before, 8);
}

TEST(corpos, nada_atravessa_o_chao_numa_pancada) {
    make_hills();
    std::vector<Body> all;
    for (int i = 0; i < 30; ++i) {
        const float x = 40.0f + 1.7f * (float)i, z = 60.0f;
        all.push_back(crate(x, terrain_support_y(*g_world, x, z) + 12.0f, z, 0.15f, 5.0f));
        set_velocity(all.back(), {0.0f, -60.0f, 0.0f}, {3.0f, 0.0f, 7.0f});
    }
    run(4.0f);
    for (const Body body : all) {
        const Vec3 at = pose(body).position;
        CHECK_GE(at.y, terrain_surface_y(*g_world, at.x, at.z) - 0.05f);
    }
}

TEST(corpos, objetos_soltos_dormem_reagem_e_tem_limite) {
    make_plain();
    using namespace loose;
    // Sem o sorteio do mundo: so' o que este teste poe.
    for (int i = 0; i < kMost; ++i) loose::update(*g_world, kStep);
    const int natural = count();
    std::vector<Body> mine;
    for (int i = 0; i < 3 * kMost; ++i) {
        const float x = 40.0f + 1.4f * (float)(i % 16), z = 40.0f + 1.4f * (float)(i / 16);
        const Body body = loose::spawn((Kind)(i % 3), {x, kFloor, z}, 0.25f, (float)i);
        if (body != kNone) mine.push_back(body);
    }
    CHECK_LE(count(), kMost);
    CHECK_EQ((int)mine.size(), kMost - natural);
    REQUIRE(mine.size() > 8);
    run(3.0f);
    CHECK_LE(stats().bodies_awake, 0);
    for (const Body body : mine) CHECK_GE(pose(body).position.y, kFloor - 0.02f);

    // Tiro.
    const Vec3 target = pose(mine[1]).position, from{target.x, target.y + 0.4f, target.z - 5.0f};
    float reach = 30.0f;
    const Vec3 way = vec3_normalize(vec3_sub(target, from));
    CHECK(shoot(from, way, reach, 20.0f));
    CHECK_LE(reach, 5.2f);
    run(1.0f);
    CHECK_GE(vec3_length(vec3_sub(pose(mine[1]).position, target)), 0.03f);
    reach = 30.0f;
    CHECK(!shoot({10.0f, kFloor + 3.0f, 10.0f}, {0.0f, 1.0f, 0.0f}, reach, 20.0f));
    CHECK_NEAR(reach, 30.0f, 0.001f);

    // Explosao.
    const Vec3 center = pose(mine[5]).position;
    explosion({center.x + 1.0f, kFloor, center.z}, 5.0f, 300.0f);
    run(2.0f);
    CHECK_GE(vec3_length(vec3_sub(pose(mine[5]).position, center)), 0.3f);
    run(8.0f);
    CHECK_LE(stats().bodies_awake, 0);
}

TEST(corpos, jogador_chuta_pedra_e_nao_atravessa_caixa_pesada) {
    make_plain();
    const Body stone = loose::spawn(loose::Kind::Rock, {(float)kMid, kFloor, (float)kMid + 2.0f}, 0.2f, 0.0f);
    const Body heavy = crate((float)kMid + 10.0f, kFloor + 0.61f, (float)kMid + 2.0f, 0.6f, 900.0f);
    run(0.5f);
    const Vec3 before = pose(stone).position;
    float nearest = 9.0f;                   // do jogador ao meio da caixa, no eixo em que ele esta' mais longe
    const auto walk = [&](float x) {
        g_player.pos = {x, (float)kMid};
        for (int i = 0; i < 100; ++i) {
            g_player.pos.y += 3.0f * kStep;
            update(*g_world, kStep);
            const Vec3 box = pose(heavy).position;
            nearest = std::min(nearest, std::max(std::fabs(g_player.pos.x - box.x), std::fabs(g_player.pos.y - box.z)));
        }
    };
    walk((float)kMid);
    CHECK_GE(pose(stone).position.z, before.z + 0.5f);
    walk((float)kMid + 10.0f);
    CHECK_GE(nearest, 0.8f);
}
