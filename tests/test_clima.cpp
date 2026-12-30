// O clima (weather.h): a tempestade que chega, dura e passa, a chuva que molha, e nada disso sozinho.

#include "test_framework.h"

#include "game_state.h"
#include "player_physics.h"
#include "weather.h"

#include <cmath>

extern float g_day_time;

static void let_pass(float seconds) {
    constexpr float kStep = 1.0f / 30.0f;
    for (float t = 0.0f; t < seconds; t += kStep) weather_update(kStep);
}

TEST(clima, sozinho_fica_calmo) {
    let_pass(3600.0f);
    CHECK(weather_now().kind == Weather::Calm);
    CHECK_EQ(weather_now().wind, 0.0f);
    CHECK_EQ(weather_now().storm, 0.0f);
    CHECK_EQ(weather_now().rain, 0.0f);
}

TEST(clima, livre_so_quando_permitido) {
    weather_allow_wild(true);
    bool changed = false;
    for (int minute = 0; minute < 20 && !changed; ++minute) {
        let_pass(60.0f);
        changed = weather_now().kind != Weather::Calm;
    }
    CHECK(changed);
}

TEST(clima, parede_chega_dura_e_passa) {
    weather_request(Weather::DustStorm, 20.0f);
    let_pass(5.0f);
    CHECK(weather_now().gap > 600.0f);          // da' para ver chegando
    CHECK_EQ(weather_now().storm, 0.0f);
    let_pass(30.0f);
    CHECK(weather_now().gap < 0.0f);
    CHECK(weather_now().storm > 0.95f);
    CHECK(weather_now().wind > 0.5f);
    let_pass(50.0f);
    CHECK(weather_now().kind == Weather::Calm);
    CHECK_EQ(weather_now().storm, 0.0f);
    CHECK(weather_now().gap > 1e5f);
}

TEST(clima, calmo_dispersa_a_tempestade_aos_poucos) {
    weather_request(Weather::DustStorm, 600.0f);
    let_pass(40.0f);
    weather_request(Weather::Calm, 0.0f);
    float before = weather_now().storm;
    for (int i = 0; i < 30 * 20; ++i) {
        weather_update(1.0f / 30.0f);
        CHECK(std::fabs(weather_now().storm - before) < 0.02f);
        before = weather_now().storm;
    }
    CHECK_EQ(before, 0.0f);
}

TEST(clima, mesmo_pedido_so_prorroga) {
    weather_request(Weather::DustStorm, 10.0f);
    let_pass(40.0f);
    const float gap = weather_now().gap;
    weather_request(Weather::DustStorm, 60.0f);
    let_pass(1.0f);
    CHECK(weather_now().gap < gap + 1.0f);      // a parede nao volta para longe
    let_pass(30.0f);
    CHECK(weather_now().storm > 0.95f);
}

TEST(clima, chuva_molha_e_o_chao_seca_devagar) {
    weather_request(Weather::Rain, 30.0f);
    let_pass(25.0f);
    CHECK_NEAR(weather_now().rain, 1.0f, 0.01f);
    CHECK_NEAR(weather_now().wet, 1.0f, 0.01f);
    let_pass(20.0f);
    CHECK_EQ(weather_now().rain, 0.0f);
    CHECK(weather_now().wet > 0.5f);
    let_pass(80.0f);
    CHECK_EQ(weather_now().wet, 0.0f);
}

TEST(clima, dentro_da_poeira_nao_se_ve_longe) {
    g_day_time = 0.5f * kDayLength;
    weather_request(Weather::DustStorm, 600.0f);
    let_pass(45.0f);
    gfx::Environment env;
    env.sun_color = {2.8f, 2.4f, 2.0f};
    env.sky_ambient = {0.7f, 0.7f, 0.7f};
    weather_light(env);
    CHECK(std::exp(-env.storm.density * 25.0f) < 0.10f);    // a 25 m sobra menos de um decimo
    CHECK(std::exp(-env.storm.density * 5.0f) > 0.40f);     // o que esta' perto ainda se ve'
    CHECK(env.sun_color.x < 0.2f);
    CHECK(env.sky_ambient.x > 1.3f * env.sky_ambient.z);    // luz difusa laranja
}

TEST(clima, visao_das_criaturas) {
    CHECK_EQ(weather_sight(30.0f, 0.0f), 30.0f);
    CHECK_NEAR(weather_sight(30.0f, 1.0f), 12.0f, 0.001f);
    CHECK_EQ(weather_sight(8.0f, 1.0f), 8.0f);              // nunca aumenta
    float before = 30.0f;
    for (float storm = 0.0f; storm <= 1.0f; storm += 0.05f) {
        CHECK(weather_sight(30.0f, storm) <= before);
        before = weather_sight(30.0f, storm);
    }
}
