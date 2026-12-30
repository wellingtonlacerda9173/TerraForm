#include "world_parts.h"

#include "game_clock.h"
#include "math_core.h"
#include "config_types.h"       // MapWaypoint, MiniMapRuntime
#include "player_physics.h"     // g_player
#include "render_primitives.h"
#include "terrain_surface.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern MiniMapRuntime g_minimap;

// A seta do HUD diz a direcao do marcador; este facho diz o LUGAR, na aproximacao final. Ao contrario
// do farol da base, ele e' mais alto (aparece acima do relevo) e some quando o jogador CHEGA: um pilar
// em cima da cabeca so' atrapalharia. So' o ultimo marcador colocado: 24 fachos seriam ilegiveis.
void waypoint_beam_draw(gfx::Pass pass) {
    if (pass != gfx::Pass::Transparent) return;
    const auto& all = g_minimap.waypoints;
    const auto active = std::find_if(all.rbegin(), all.rend(), [](const MapWaypoint& w) { return w.visible; });
    if (active == all.rend() || !g_world->in_bounds(active->x, active->y)) return;

    const float distance = std::hypot(g_player.pos.x - (float)active->x, g_player.pos.y - (float)active->y);
    const float near_fade = std::clamp((distance - 3.0f) / 6.0f, 0.0f, 1.0f);
    if (distance > 400.0f || near_fade <= 0.01f) return;

    const float pulse = 0.55f + 0.45f * std::sin(animation_cycle(2.2));
    float ground = terrain_surface_y(*g_world, (float)active->x, (float)active->y), water = 0.0f;
    if (terrain_water_level(*g_world, (float)active->x, (float)active->y, water)) ground = std::max(ground, water);
    gfx::begin_glow();
    render_light_column_3d({(float)active->x + 0.5f, ground, (float)active->y + 0.5f}, 55.0f, 0.32f, 1.6f + 0.5f * pulse,
                           active->r, active->g, active->b, near_fade * (0.35f + 0.35f * pulse));
    gfx::end_glow();
}
