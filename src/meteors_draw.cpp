#include "world_parts.h"

#include "math_core.h"
#include "noise.h"              // lerp
#include "render_primitives.h"

#include <cmath>

// Cubo incandescente do alto do ceu ate o chao, com rastro pela mesma trajetoria e halo em volta: sem
// eles o cubo parecia se teletransportar.
void meteors_draw(gfx::Pass pass) {
    if (g_meteors.empty() || pass == gfx::Pass::Shadow) return;
    rlSetTexture(rlGetTextureIdDefault());
    if (pass == gfx::Pass::Opaque) {
        gfx::Emissive hot(3.0f);
        for (const FallingMeteor& m : g_meteors) {
            const float k = 0.85f + 0.15f * std::sin(m.t * 20.0f);
            render_cube_3d(m.x, lerp(m.start_y, m.target_y, clamp01(m.t / m.duration)), m.z, 0.55f, k, 0.55f * k, 0.15f * k);
        }
        return;
    }
    gfx::begin_glow();
    for (const FallingMeteor& m : g_meteors) {
        const float u = clamp01(m.t / m.duration);
        const float y = lerp(m.start_y, m.target_y, u);
        const float trail_y = lerp(m.start_y, m.target_y, clamp01(u - 0.06f));
        render_beam_3d({m.x, trail_y, m.z}, {m.x, y, m.z}, 0.30f, 1.0f, 0.55f, 0.15f, 0.55f);
        render_glow_disc_3d({m.x, y, m.z}, 0.70f, 1.0f, 0.62f, 0.22f, 0.45f, 12);
    }
    gfx::end_glow();
}
