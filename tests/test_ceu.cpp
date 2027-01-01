// O ceu (sky.h): o sol que se ve', a luz e a sombra apontam para o mesmo lado, e a cor do ar muda sem salto.

#include "test_framework.h"

#include "game_state.h"
#include "lighting.h"
#include "player_physics.h"
#include "raymath.h"
#include "sky.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern float g_day_time;
extern int g_base_x, g_base_y;

static float phase_now() { return std::fmod(g_day_time, kDayLength) / kDayLength; }

TEST(ceu, sol_visto_e_luz_apontam_para_o_mesmo_lado) {
    g_world = new World(256, 256, 1, false);
    g_base_x = g_base_y = 128;
    teleport_player_to(128, 150);
    int by_sun = 0, by_moon = 0;
    for (int i = 0; i < 48; ++i) {
        g_day_time = kDayLength * (3.0f + (float)i / 48.0f);
        CASE("fase " << phase_now());
        const gfx::Sky sky = sky_now(phase_now(), 0.0f);
        const gfx::Environment env = lighting_environment(sky, 1000.0f);
        const float light = env.sun_color.x + env.sun_color.y + env.sun_color.z;
        if (light <= 0.0f) continue;
        // A sombra e' projetada por env.sun_dir (gfx.cpp); o disco e as luas, desenhados por sky.
        const Vector3 from = Vector3Normalize(env.sun_dir);
        const float sun = Vector3DotProduct(from, Vector3Normalize(sky.sun_dir));
        const float moon = std::max(Vector3DotProduct(from, sky.moon_dir[0]), Vector3DotProduct(from, sky.moon_dir[1]));
        CHECK(from.y > 0.0f);
        if (sky_sun_height(phase_now()) > 0.0f) {
            CHECK(sun > 0.99999f);
            ++by_sun;
        } else {
            CHECK(std::max(sun, moon) > 0.99999f);
            by_moon += moon > 0.99999f;
        }
    }
    CHECK(by_sun > 15);
    CHECK(by_moon > 10);
}

TEST(ceu, sol_nasce_de_um_lado_e_se_poe_do_outro) {
    CHECK(sky_sun_direction(0.27f).x > 0.8f);
    CHECK(sky_sun_direction(0.73f).x < -0.8f);
    CHECK(sky_sun_direction(0.5f).y > 0.7f);
    CHECK(sky_sun_direction(0.0f).y < -0.7f);
}

TEST(ceu, da_areia_ao_azul) {
    const gfx::Sky dusty = sky_now(0.5f, 0.0f), clear = sky_now(0.5f, 1.0f);
    CHECK(dusty.horizon.x > dusty.horizon.z * 1.3f);
    CHECK(dusty.zenith.x > dusty.zenith.z);
    CHECK(clear.zenith.z > clear.zenith.x * 2.0f);
    CHECK(dusty.horizon.y > gfx::from_display({0.0f, 0.70f, 0.0f}).y);     // claro, nao marrom
    CHECK_EQ(dusty.clouds, 0.0f);
    CHECK(clear.clouds > 0.3f);
    // Por do sol: azul em volta do sol em Marte, laranja no planeta terraformado.
    CHECK(sky_now(0.745f, 0.0f).halo.z > sky_now(0.745f, 0.0f).halo.x);
    CHECK(sky_now(0.745f, 1.0f).halo.x > sky_now(0.745f, 1.0f).halo.z);
}

static float difference(const gfx::Sky& a, const gfx::Sky& b) {
    return Vector3Distance(a.zenith, b.zenith) + Vector3Distance(a.horizon, b.horizon) + Vector3Distance(a.glow, b.glow) +
           Vector3Distance(a.halo, b.halo);
}

TEST(ceu, cor_muda_sem_salto) {
    for (float atmosphere : {0.0f, 0.5f, 1.0f})
        for (int i = 0; i < 2000; ++i)
            CHECK(difference(sky_now((float)i / 2000.0f, atmosphere), sky_now((float)(i + 1) / 2000.0f, atmosphere)) < 0.06f);
    for (int i = 0; i < 100; ++i)
        CHECK(difference(sky_now(0.5f, (float)i / 100.0f), sky_now(0.5f, (float)(i + 1) / 100.0f)) < 0.12f);
}
