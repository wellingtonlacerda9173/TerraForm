#include "world_parts.h"

#include "blocks.h"
#include "items_particles.h"    // g_drops, g_target_drop
#include "render_primitives.h"
#include "textures.h"
#include "world.h"

#include <cmath>

void drops_draw(gfx::Pass pass) {
    if (pass == gfx::Pass::Transparent || g_drops.empty() || g_tex_atlas == 0) return;
    rlSetTexture(g_tex_atlas);
    for (size_t i = 0; i < g_drops.size(); ++i) {
        const ItemDrop& d = g_drops[i];
        if (!gfx::visible({d.x, d.y, d.z}, 0.4f)) continue;
        const BlockTex tex = block_tex(d.item);
        float r = 1.0f, g = 1.0f, b = 1.0f, a = 1.0f;
        if (tex.uses_tint) block_color(d.item, (int)d.z, g_world->h, r, g, b, a);
        // O drop sob a mira fica um pouco maior: e' o que diz que da para pegar.
        const float size = (int)i == g_target_drop ? 0.42f : 0.34f;
        render_cube_3d_tex(d.x, d.y + 0.03f * std::sin(d.t * 4.0f), d.z, size, tex.top, tex.side, tex.bottom, r, g, b);
    }
    rlSetTexture(rlGetTextureIdDefault());
}
