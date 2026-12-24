#pragma once

#include "gfx/gfx.h"

#include <vector>

// Partes do mundo sem modulo proprio, cada uma no arquivo de mesmo nome. Quem chama e' draw_world()
// (main.cpp), uma vez por passe: a parte desenha so' o que pertence a ele.

void player_draw(gfx::Pass pass);
void drops_draw(gfx::Pass pass);
void meteors_draw(gfx::Pass pass);
void selection_draw(gfx::Pass pass);        // rachadura e barra do bloco sendo minerado
void base_beacon_draw(gfx::Pass pass);
void waypoint_beam_draw(gfx::Pass pass);

// Blocos sobre o solo e pilhas construidas. A procura no mundo e' uma por quadro; os passes so'
// percorrem o que ela achou.
void objects_collect(int center_x, int center_z, int radius);
void objects_draw(gfx::Pass pass);

// Meteoro raro que cai de verdade no mundo (update_meteors, main.cpp) e deixa um Cristal.
struct FallingMeteor {
    float x = 0.0f, z = 0.0f;
    float start_y = 0.0f, target_y = 0.0f;
    float t = 0.0f;
    float duration = 1.6f;
};
extern std::vector<FallingMeteor> g_meteors;
