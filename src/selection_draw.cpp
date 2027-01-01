#include "world_parts.h"

#include "blocks.h"
#include "building_interaction.h"       // pad_aim
#include "camera.h"
#include "math_core.h"          // kHeightScale, DEBUG_DRAW_COLLISIONS
#include "player_physics.h"
#include "render_primitives.h"
#include "terrain_surface.h"
#include "textures.h"
#include "ui/hud.h"             // cor_do_elemento
#include "ui/ui_theme.h"
#include "ui_menu.h"            // menu_covers_screen
#include "world.h"

#include <algorithm>
#include <cmath>
#include <tuple>

extern bool g_debug;
extern bool g_has_target, g_has_place_target;
extern int g_target_x, g_target_y, g_place_x, g_place_y;
extern int g_mine_block_x, g_mine_block_y;
extern float g_mine_progress;

namespace {

bool is_player_tile(int tx, int tz) {
    const Vec2 pos = get_player_render_pos();
    return tx == world_to_tile(pos.x) && tz == world_to_tile(pos.y);
}

// Altura em que uma marca pousa sobre o tile.
float mark_height(int tx, int tz) {
    const Block block = g_world->get(tx, tz);
    float base_y = terrain_grid_y(*g_world, 2 * tx, 2 * tz);
    if (block == Block::Water) terrain_water_level(*g_world, (float)tx, (float)tz, base_y);
    if (block == Block::Leaves) {
        float level = 0.0f;
        return terrain_water_level(*g_world, (float)tx, (float)tz, level) && level > base_y ? level + 0.03f : base_y + 0.60f;
    }
    if (block == Block::Water) return base_y - 0.18f;
    if (block == Block::Air || is_ground_like(block)) return base_y + 0.01f;
    return base_y + get_block_height(block);
}

void tile_outline(int tx, int tz, float r, float g, float b, float a) {
    const float half = 0.52f, y = mark_height(tx, tz) + 0.01f;
    const Vec3 corner[4] = {{(float)tx - half, y, (float)tz - half}, {(float)tx + half, y, (float)tz - half},
                            {(float)tx + half, y, (float)tz + half}, {(float)tx - half, y, (float)tz + half}};
    for (int i = 0; i < 4; ++i) render_line_3d(corner[i], corner[(i + 1) % 4], r, g, b, a);
}

void flat_bar(float x, float y, float z, float w, float h, float r, float g, float b, float a) {
    rlBegin(RL_QUADS);
    rlColor4f(r, g, b, a);
    rlVertex3f(x, y, z);
    rlVertex3f(x + w, y, z);
    rlVertex3f(x + w, y, z + h);
    rlVertex3f(x, y, z + h);
    rlEnd();
}

// ============= Mira sem cursor (docs/design/controle-e-cooperativo.md, 1.4) =============

void face(const Vec3& a, const Vec3& b, const Vec3& c, const Vec3& d, Color cor, float alpha) {
    rlBegin(RL_QUADS);
    rlColor4f(cor.r / 255.0f, cor.g / 255.0f, cor.b / 255.0f, alpha);
    for (const Vec3& p : {a, b, c, d, d, c, b, a}) rlVertex3f(p.x, p.y, p.z);     // os dois lados
    rlEnd();
}

// Traco virado para a camera, com a mesma largura na tela (px de 1080) a qualquer distancia.
void stroke(const Vec3& a, const Vec3& b, float px, Color cor, float alpha) {
    const Vec3 eye = vec3_sub(g_camera.position, a);
    const float metres = px * vec3_length(eye) * 2.0f * std::tan(kCameraFovDegrees * kPi / 360.0f) / 1080.0f;
    const Vec3 side = vec3_scale(vec3_normalize(vec3_cross(vec3_sub(b, a), eye)), 0.5f * metres);
    face(vec3_sub(a, side), vec3_add(a, side), vec3_add(b, side), vec3_sub(b, side), cor, alpha);
}

// 24 marcas deitadas no solo em volta da coluna; `fill` acende as primeiras na tinta do elemento.
void target_ring(float x, float z, Color cor, float fill) {
    constexpr int kMarks = 24;
    constexpr float kRadius = 0.66f, kAbove = 0.02f;
    const auto on_ground = [&](float angle, float reach) {
        const float px = x + std::sin(angle) * reach, pz = z + std::cos(angle) * reach;
        float level = 0.0f;
        const float ground = terrain_surface_y(*g_world, px, pz);
        return Vec3{px, (terrain_water_level(*g_world, px, pz, level) ? std::max(level, ground) : ground) + kAbove, pz};
    };
    const gfx::Emissive bright;
    for (int i = 0; i < kMarks; ++i) {
        const float angle = 2.0f * kPi * (float)i / kMarks;
        const bool major = i % 6 == 0, lit = (float)i < fill * kMarks;
        const Vec3 a = on_ground(angle, kRadius * (major ? 0.74f : 0.86f)), b = on_ground(angle, kRadius);
        const float px = major ? 4.4f : 3.2f;
        stroke(a, b, px + 3.0f, ui::kTinta, 0.55f);
        stroke(a, b, px, lit ? cor : ui::kOsso, lit ? 1.0f : 0.45f);
    }
}

void ghost_block(int tx, int tz, Color cor) {
    const float y = terrain_support_y(*g_world, (float)tx, (float)tz) + 0.01f;
    Vec3 low[4], high[4];
    for (int i = 0; i < 4; ++i) {
        const float x = (float)tx + (i == 1 || i == 2 ? 0.5f : -0.5f), z = (float)tz + (i < 2 ? -0.5f : 0.5f);
        low[i] = {x, y, z};
        high[i] = {x, y + 1.0f, z};
    }
    face(high[0], high[1], high[2], high[3], cor, 0.22f);
    for (int i = 0; i < 4; ++i) face(low[i], low[(i + 1) % 4], high[(i + 1) % 4], high[i], cor, 0.08f);
    const gfx::Emissive bright;         // so' as linhas: faces acesas tapariam o que esta' atras
    for (const auto& [ink, px, alpha] : {std::tuple{ui::kTinta, 5.0f, 0.45f}, std::tuple{cor, 2.4f, 1.0f}})
        for (int i = 0; i < 4; ++i) {
            stroke(low[i], low[(i + 1) % 4], px, ink, alpha);
            stroke(high[i], high[(i + 1) % 4], px, ink, alpha);
            stroke(low[i], high[i], px, ink, alpha);
        }
}

void draw_pad_aim(const PadAim& aim) {
    if (aim.ghost) ghost_block(g_place_x, g_place_y, aim.refusal.empty() ? ui::kLume : ui::kAmbar);
    else if (aim.ring) target_ring(aim.x, aim.z, ui::cor_do_elemento(aim.prize), g_mine_progress > 0.0f ? g_mine_progress : 1.0f);
}

}  // namespace

void selection_draw(gfx::Pass pass) {
    if (pass != gfx::Pass::Transparent) return;
    rlSetTexture(rlGetTextureIdDefault());

    // Contornos do alvo (branco) e de onde o bloco sera colocado (azul): so' no diagnostico de fisica.
    if (g_debug && DEBUG_DRAW_COLLISIONS) {
        gfx::Emissive bright;
        if (g_has_target && g_world->in_bounds(g_target_x, g_target_y) && !is_player_tile(g_target_x, g_target_y))
            tile_outline(g_target_x, g_target_y, 1.0f, 1.0f, 1.0f, 0.80f);
        if (g_has_place_target && g_world->in_bounds(g_place_x, g_place_y) && !is_player_tile(g_place_x, g_place_y))
            tile_outline(g_place_x, g_place_y, 0.05f, 0.65f, 1.0f, 0.65f);
    }

    const PadAim& aim = pad_aim();
    if (!menu_covers_screen()) draw_pad_aim(aim);

    const bool mining = g_has_target && g_tex_atlas != 0 && g_mine_progress > 0.001f &&
                        g_mine_block_x == g_target_x && g_mine_block_y == g_target_y;
    if (!mining) return;

    const float y = mark_height(g_target_x, g_target_y) + 0.002f;
    const int level = std::clamp((int)(g_mine_progress * 8.0f), 0, 7);
    rlSetTexture(g_tex_atlas);
    render_plane_3d_tex((float)g_target_x, y, (float)g_target_y, 1.04f, (Tile)((int)Tile::Crack1 + level), 1.0f, 1.0f, 1.0f);
    rlSetTexture(rlGetTextureIdDefault());

    // Barra de progresso: brilha, para se ler tambem de noite. No controle o progresso esta' no centro da tela.
    if (aim.ring || is_player_tile(g_target_x, g_target_y)) return;
    gfx::Emissive bright;
    const float w = 0.84f, h = 0.06f, x = (float)g_target_x - w * 0.5f, z = (float)g_target_y - 0.56f;
    flat_bar(x, y + 0.012f, z, w, h, 0.02f, 0.02f, 0.03f, 0.78f);
    flat_bar(x + 0.01f, y + 0.013f, z + 0.01f, std::clamp(g_mine_progress, 0.0f, 1.0f) * (w - 0.02f), h - 0.02f,
             0.95f, 0.82f, 0.26f, 0.92f);
}
