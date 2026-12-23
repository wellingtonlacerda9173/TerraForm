#include "ui_hud.h"

#include "camera.h"
#include "config_types.h"
#include "font.h"
#include "game_state.h"
#include "lighting.h"
#include "math_core.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "render_primitives.h"
#include "session_state.h"
#include "ui/hud.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <string>

extern float g_day_time;
extern bool g_debug;
extern PhysicsConfig g_physics_cfg;

bool g_hud_pointer_over_button = false;
bool g_hide_hud = false;

static void debug_texto(int win_h) {
    if (g_debug) {
            char buf[256];
            snprintf(buf, sizeof(buf), "XZ: %.1f,%.1f  Y: %.2f  Chao: %.1f  %s  Mat: %s  VelXY: %.2f",
                g_player.pos.x, g_player.pos.y, g_player.pos_y, g_player.ground_height,
                g_player.on_ground ? "NO CHAO" : "NO AR",
                g_physics.terrain_name.c_str(),
                vec2_length(g_player.vel));
            draw_text(20.0f, win_h - 136.0f, buf, 0.85f, 0.85f, 0.90f, 0.95f);
             
            snprintf(buf, sizeof(buf), "VelY: %.2f  Normal:(%.2f, %.2f, %.2f)  Coy:%.2f Buf:%.2f  %s%s%s",
                g_player.vel_y,
                g_physics.ground_normal.x, g_physics.ground_normal.y, g_physics.ground_normal.z,
                g_physics.coyote_timer, g_physics.jump_buffer_timer,
                g_physics.sliding ? "SLIDE " : "",
                g_physics.stepped ? "STEP " : "",
                (g_physics.hit_x || g_physics.hit_z) ? "HIT" : "");
            draw_text(20.0f, win_h - 118.0f, buf, 0.85f, 0.85f, 0.90f, 0.95f);

            snprintf(buf, sizeof(buf), "Cam: yaw=%.0f pitch=%.0f dist=%.1f mode=%s(%s) occ=%.2f encl=%.2f",
                g_camera.yaw, g_camera.pitch, g_camera.distance,
                camera_mode_name(g_camera_mode), g_camera_mode_reason.c_str(),
                g_camera_obstruction, g_camera_enclosed);
            draw_text(420.0f, win_h - 100.0f, buf, 0.85f, 0.85f, 0.90f, 0.95f);

            snprintf(buf, sizeof(buf), "Phys: dt=%.4f alpha=%.2f cam_hide=%.2fs cam_rays=%d",
                g_physics_cfg.fixed_timestep, g_physics.alpha, g_camera_hidden_time, g_camera_debug_ray_count);
            draw_text(420.0f, win_h - 82.0f, buf, 0.85f, 0.85f, 0.90f, 0.95f);
        }
}

void render_hud(int win_w, int win_h) {
    // === MUDAR PARA PROJECAO 2D PARA HUD ===
    // rlgl so aplica a projecao ao desenhar o lote: sem o flush, a geometria 3D pendente sairia na ortho 2D.
    rlDrawRenderBatchActive();
    g_frame_fog.enabled = false; // era glDisable(GL_FOG)
    rlDisableDepthTest();
    rlMatrixMode(RL_PROJECTION);
    rlLoadIdentity();
    rlOrtho(0, win_w, win_h, 0, -1, 1);
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();

    // === VINHETA (RTX FAKE - efeito cinematico) ===
    if (g_lighting.enabled && g_lighting.vignette_intensity > 0.0f) {
        rlSetBlendMode(RL_BLEND_ALPHA);

        // Desenhar vinheta como gradiente radial usando quads
        float cx = win_w * 0.5f;
        float cy = win_h * 0.5f;
        float max_dist = std::sqrt(cx * cx + cy * cy);
        float vignette_start = g_lighting.vignette_radius * max_dist;

        // Criar overlay de vinheta com gradiente
        int segments = 32;
        for (int ring = 0; ring < 8; ++ring) {
            float inner_r = vignette_start + ring * (max_dist - vignette_start) / 8.0f;
            float outer_r = vignette_start + (ring + 1) * (max_dist - vignette_start) / 8.0f;
            float inner_alpha = (float)ring / 8.0f * g_lighting.vignette_intensity;
            float outer_alpha = (float)(ring + 1) / 8.0f * g_lighting.vignette_intensity;

            // GL_QUAD_STRIP -> RL_QUADS: buffer o par de vertices anterior (outer,inner) e,
            // a partir da 2a iteracao, emite o quad (prev_outer, prev_inner, cur_inner,
            // cur_outer) na mesma ordem que a strip original produziria.
            rlBegin(RL_QUADS);
            float prev_ox = 0, prev_oy = 0, prev_oa = 0;
            float prev_ix = 0, prev_iy = 0, prev_ia = 0;
            bool have_prev = false;
            for (int i = 0; i <= segments; ++i) {
                float angle = (float)i / segments * 2.0f * kPi;
                float cos_a = std::cos(angle);
                float sin_a = std::sin(angle);

                float ox = cx + outer_r * cos_a, oy = cy + outer_r * sin_a;
                float ix = cx + inner_r * cos_a, iy = cy + inner_r * sin_a;

                if (have_prev) {
                    rlColor4f(0.0f, 0.0f, 0.0f, prev_oa); rlVertex2f(prev_ox, prev_oy);
                    rlColor4f(0.0f, 0.0f, 0.0f, prev_ia); rlVertex2f(prev_ix, prev_iy);
                    rlColor4f(0.0f, 0.0f, 0.0f, inner_alpha); rlVertex2f(ix, iy);
                    rlColor4f(0.0f, 0.0f, 0.0f, outer_alpha); rlVertex2f(ox, oy);
                }
                prev_ox = ox; prev_oy = oy; prev_oa = outer_alpha;
                prev_ix = ix; prev_iy = iy; prev_ia = inner_alpha;
                have_prev = true;
            }
            rlEnd();
        }
    }
    
    if (g_hide_hud) return;

    // === DEBUG: VISUALIZAR LIGHTMAP ===
    if (g_debug_lightmap && g_lighting.enabled) {
        float debug_size = 150.0f;
        float debug_x = win_w - debug_size - 10.0f;
        float debug_y = 10.0f;
        float cell_size = debug_size / kLightmapSize;
        
        // Fundo
        rlBegin(RL_QUADS);
        rlColor4f(0.0f, 0.0f, 0.0f, 0.8f);
        rlVertex2f(debug_x - 5, debug_y - 5);
        rlVertex2f(debug_x + debug_size + 5, debug_y - 5);
        rlVertex2f(debug_x + debug_size + 5, debug_y + debug_size + 5);
        rlVertex2f(debug_x - 5, debug_y + debug_size + 5);
        rlEnd();

        // Lightmap pixels
        for (int z = 0; z < kLightmapSize; ++z) {
            for (int x = 0; x < kLightmapSize; ++x) {
                int idx = z * kLightmapSize + x;
                float r = std::min(1.0f, g_lightmap_r[idx]);
                float g = std::min(1.0f, g_lightmap_g[idx]);
                float b = std::min(1.0f, g_lightmap_b[idx]);

                float px = debug_x + x * cell_size;
                float py = debug_y + z * cell_size;
                rlBegin(RL_QUADS);
                rlColor4f(r, g, b, 1.0f);
                rlVertex2f(px, py);
                rlVertex2f(px + cell_size, py);
                rlVertex2f(px + cell_size, py + cell_size);
                rlVertex2f(px, py + cell_size);
                rlEnd();
            }
        }
        
        // Label
        draw_text(debug_x, debug_y + debug_size + 10.0f, "LIGHTMAP DEBUG", 0.9f, 0.9f, 0.3f, 1.0f);
    }
    
    // === DEBUG: VISUALIZAR LUZES ===
    if (g_debug_lights && g_lighting.enabled) {
        float debug_y = g_debug_lightmap ? 180.0f : 10.0f;
        char buf[128];
        snprintf(buf, sizeof(buf), "Luzes ativas: %d", (int)g_lights.size());
        draw_text(win_w - 200.0f, debug_y, buf, 0.9f, 0.9f, 0.3f, 1.0f);
        
        float y_offset = debug_y + 20.0f;
        for (size_t i = 0; i < std::min(g_lights.size(), (size_t)8); ++i) {
            const auto& light = g_lights[i];
            snprintf(buf, sizeof(buf), "L%d: (%.1f,%.1f) r=%.1f i=%.2f", 
                (int)i, light.x, light.y, light.radius, light.intensity);
            draw_text(win_w - 200.0f, y_offset, buf, light.r, light.g, light.b, 1.0f);
            y_offset += 15.0f;
        }
    }
    
    ui::hud_desenhar(win_w, win_h);
    debug_texto(win_h);
}

// ============= Barra de elementos - ver comentario em ui_hud.h =============
const Block kElementSlots[kElementSlotCount] = {
    // Os 6 de sempre, na mesma ordem - a vista inicial (scroll 0) e' identica a barra antiga.
    Block::Dirt, Block::Stone, Block::Iron, Block::Copper, Block::Coal, Block::Wood,
    // Os que nao tinham slot nenhum na barra.
    Block::Sand, Block::Ice, Block::Crystal, Block::Metal, Block::Components,
    Block::Organic, Block::RefinedAlloy,
};

bool g_hud_pointer_over_elements = false;

static int g_elem_scroll = 0;
SESSION_STATE(g_elem_scroll);
SESSION_STATE(g_hud_pointer_over_button);
SESSION_STATE(g_hud_pointer_over_elements);

int hud_elements_scroll() { return g_elem_scroll; }

void hud_elements_scroll_by(int delta) {
    ui::hud_usou_barra();
    int max_scroll = kElementSlotCount - kElementVisibleSlots;
    if (max_scroll < 0) max_scroll = 0;
    g_elem_scroll += delta;
    if (g_elem_scroll < 0) g_elem_scroll = 0;
    if (g_elem_scroll > max_scroll) g_elem_scroll = max_scroll;
}
