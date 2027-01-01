// O som decidido sem placa: o mesmo caminho do jogo (src/audio/system.h), com a cena montada 'a mao.

#include "test_framework.h"

#include "audio/system.h"

TEST(som, passo_troca_com_o_material) {
    CHECK_EQ(audio::step_sound(audio::Ground::Sand), audio::Sfx::StepSand);
    CHECK_EQ(audio::step_sound(audio::Ground::Ice), audio::Sfx::StepIce);
}
