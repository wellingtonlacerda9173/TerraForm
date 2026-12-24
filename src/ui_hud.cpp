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
    rlDisableDepthTest();
    rlMatrixMode(RL_PROJECTION);
    rlLoadIdentity();
    rlOrtho(0, win_w, win_h, 0, -1, 1);
    rlMatrixMode(RL_MODELVIEW);
    rlLoadIdentity();

    if (g_hide_hud) return;

    // === DEBUG: VISUALIZAR LUZES ===
    if (g_debug_lights && g_lighting.enabled) {
        float debug_y = 10.0f;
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
