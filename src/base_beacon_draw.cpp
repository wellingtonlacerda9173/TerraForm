#include "world_parts.h"

#include "config_types.h"       // BaseConfig
#include "game_clock.h"
#include "math_core.h"
#include "player_physics.h"     // g_player
#include "render_primitives.h"
#include "terrain_surface.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern BaseConfig g_base_cfg;
extern int g_base_x, g_base_y;

// Farol da base: aparece quando o jogador se afasta, mais forte quanto mais longe.
void base_beacon_draw(gfx::Pass pass) {
    if (pass != gfx::Pass::Transparent) return;
    const float distance = std::hypot(g_player.pos.x - (float)g_base_x, g_player.pos.y - (float)g_base_y);
    const float intensity = std::clamp((distance - g_base_cfg.safe_radius) / 50.0f, 0.0f, 1.0f);
    if (intensity <= 0.01f) return;

    const float pulse = 0.5f + 0.5f * std::sin(animation_cycle(g_base_cfg.beacon_pulse_speed));
    const float ground = terrain_surface_y(*g_world, (float)g_base_x, (float)g_base_y);
    gfx::begin_glow();
    render_light_column_3d({(float)g_base_x + 0.5f, ground, (float)g_base_y + 0.5f}, g_base_cfg.beacon_height, 0.2f,
                           1.5f * (0.6f + 0.4f * pulse), 0.3f, 0.8f, 1.0f, intensity * pulse * g_base_cfg.beacon_alpha);
    gfx::end_glow();
}
