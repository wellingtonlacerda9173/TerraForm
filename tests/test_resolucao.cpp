// Resolucao dinamica da cena (gfx/scale.h).

#include "test_framework.h"

#include "gfx/scale.h"

#include <cmath>

using gfx::DynamicScale;

// Placa de mentira: parte do custo nao depende da resolucao. Devolve quantas trocas houve.
static int play(DynamicScale& scale, float fixed_ms, float full_ms, int frames, float max_scale = 1.0f) {
    int changes = 0;
    for (int i = 0; i < frames; ++i) {
        const float s = scale.scale(max_scale);
        changes += scale.add(fixed_ms + full_ms*s*s, 14.0f, max_scale);
    }
    return changes;
}

TEST(resolucao, com_folga_fica_inteira) {
    DynamicScale scale;
    CHECK_EQ(play(scale, 2.0f, 8.0f, 2000), 0);
    CHECK_EQ(scale.scale(1.0f), 1.0f);
}

TEST(resolucao, desce_ate_caber_e_para) {
    DynamicScale scale;
    play(scale, 3.0f, 17.0f, 600);
    const float s = scale.scale(1.0f);
    CHECK(s < 0.90f);
    CHECK(s > 0.65f);
    CHECK(3.0f + 17.0f*s*s < 14.0f*1.05f);
    CHECK_EQ(play(scale, 3.0f, 17.0f, 5000), 0);        // histerese: nao fica indo e voltando
}

TEST(resolucao, respeita_os_limites) {
    DynamicScale scale;
    play(scale, 20.0f, 60.0f, 3000);
    CHECK_NEAR(scale.scale(1.0f), DynamicScale::kMin, 0.001f);
    play(scale, 0.5f, 2.0f, 20000, 0.80f);
    CHECK_NEAR(scale.scale(0.80f), 0.80f, 0.001f);
}

TEST(resolucao, sobe_quando_sobra_e_so_depois_de_um_tempo) {
    DynamicScale scale;
    play(scale, 3.0f, 30.0f, 1000);
    const float low = scale.scale(1.0f);
    CHECK_EQ(play(scale, 2.0f, 6.0f, 60), 0);
    CHECK_NEAR(scale.scale(1.0f), low, 0.001f);
    play(scale, 2.0f, 6.0f, 5000);
    CHECK_NEAR(scale.scale(1.0f), 1.0f, 0.001f);
}

TEST(resolucao, quadro_estourado_sozinho_nao_conta) {
    DynamicScale scale;
    for (int i = 0; i < 3000; ++i) scale.add(i % 5 == 0 ? 60.0f : 8.0f, 14.0f, 1.0f);
    CHECK_EQ(scale.scale(1.0f), 1.0f);
}
