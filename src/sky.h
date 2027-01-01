#pragma once

#include "gfx/gfx.h"     // gfx::Sky
#include "math_core.h"   // Vec3

// ============= Ceu =============
// Aqui se decide a cor do ar e onde esta' cada astro. Quem desenha e' a placa (assets/shaders/sky.fs), e a
// nevoa usa a mesma cor (sky.glsl): o que some na distancia some na cor exata do ceu atras.

// O ceu desta hora. `atmosphere`: 0 = poeira de Marte, 1 = planeta terraformado.
gfx::Sky sky_now(float day_phase, float atmosphere);

// Altura do sol no ciclo do dia: -1 meia-noite, 0 horizonte, 1 meio-dia.
float sky_sun_height(float day_phase);

void update_shooting_stars(float dt, float day_phase);

// ============= LUZ DA LUA (fonte unica de verdade) =============
// sky_moon_state() devolve a orbita das duas luas AGORA. sky_now() a usa para POSICIONAR as luas e
// lighting.cpp para ILUMINAR: se cada lado calculasse a orbita por conta, a luz poderia vir de uma lua que
// nao esta' no ceu.
struct MoonState {
    float az1, el1;   // azimute e elevacao (radianos) da lua maior
    float az2, el2;   // idem da lua menor
};
MoonState sky_moon_state();

// Contribuicao de luz combinada das duas luas, 0..1, ponderada por elevacao e porte. NAO inclui o fator de
// noite: quem multiplica por "esta' escuro" e' lighting_environment(), que tambem conhece o sol.
float sky_moonlight();

// Direcao em que o sol e a lua que mais ilumina estao desenhados: e' de la' que vem a sombra.
Vec3 sky_sun_direction(float day_phase);
Vec3 sky_moonlight_direction();
