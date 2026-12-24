#include "raylib_platform.h"
#include "render_primitives.h"

#include "math_core.h"    // kPi, clamp01
#include "textures.h"     // Tile, UvRect, atlas_uv, kAtlasSizePx
#include "camera.h"       // g_camera.position (brilhos viram para a camera)
#include "gfx/gfx.h"      // gfx::Emissive
#include "noise.h"        // lerp

#include <cmath>

void render_line_3d(Vec3 a, Vec3 b, float r, float g, float b_col, float alpha) {
    rlBegin(RL_LINES);
    rlColor4f(r, g, b_col, alpha);
    rlVertex3f(a.x, a.y, a.z);
    rlVertex3f(b.x, b.y, b.z);
    rlEnd();
}

void render_beam_3d(Vec3 a, Vec3 b, float width, float r, float g, float b_col, float alpha) {
    Vec3 dir = vec3_sub(b, a);
    float len = vec3_length(dir);
    if (len < 0.001f) return;
    dir = vec3_scale(dir, 1.0f / len);
    Vec3 up = {0.0f, 1.0f, 0.0f};
    Vec3 right = vec3_cross(dir, up);
    if (vec3_length(right) < 0.001f) right = {1.0f, 0.0f, 0.0f};
    right = vec3_normalize(right);
    Vec3 off = vec3_scale(right, width * 0.5f);

    Vec3 a0 = vec3_sub(a, off), a1 = vec3_add(a, off);
    Vec3 b0 = vec3_sub(b, off), b1 = vec3_add(b, off);
    rlColor4f(r, g, b_col, alpha);
    rlBegin(RL_QUADS);
    rlVertex3f(a0.x, a0.y, a0.z);
    rlVertex3f(a1.x, a1.y, a1.z);
    rlVertex3f(b1.x, b1.y, b1.z);
    rlVertex3f(b0.x, b0.y, b0.z);
    rlEnd();
}

void render_glow_disc_3d(Vec3 center, float radius, float r, float g, float b_col, float alpha, int segments) {
    Vec3 to_cam = vec3_sub(g_camera.position, center);
    if (vec3_length(to_cam) < 0.001f) to_cam = {0.0f, 0.0f, 1.0f};
    to_cam = vec3_normalize(to_cam);
    Vec3 up = {0.0f, 1.0f, 0.0f};
    Vec3 right = vec3_cross(up, to_cam);
    if (vec3_length(right) < 0.001f) right = {1.0f, 0.0f, 0.0f};
    right = vec3_normalize(right);
    Vec3 disc_up = vec3_normalize(vec3_cross(to_cam, right));

    rlBegin(RL_TRIANGLES);
    float prev_x = 0.0f, prev_y = 0.0f, prev_z = 0.0f;
    bool have_prev = false;
    for (int i = 0; i <= segments; ++i) {
        float ang = (float)i / (float)segments * 2.0f * kPi;
        float ca = std::cos(ang), sa = std::sin(ang);
        Vec3 rim = vec3_add(center, vec3_add(vec3_scale(right, ca * radius), vec3_scale(disc_up, sa * radius)));
        if (have_prev) {
            rlColor4f(r, g, b_col, alpha);
            rlVertex3f(center.x, center.y, center.z);
            rlColor4f(r, g, b_col, 0.0f);
            rlVertex3f(prev_x, prev_y, prev_z);
            rlColor4f(r, g, b_col, 0.0f);
            rlVertex3f(rim.x, rim.y, rim.z);
        }
        prev_x = rim.x; prev_y = rim.y; prev_z = rim.z;
        have_prev = true;
    }
    rlEnd();
}

float g_frame_terrain_horizon = 1000.0f;

void render_plane_3d(float x, float y, float z, float size, float r, float g, float b, float a) {
    float half = size * 0.5f;
    rlColor4f(r, g, b, a);
    rlBegin(RL_QUADS);
    rlVertex3f(x - half, y, z - half);
    rlVertex3f(x + half, y, z - half);
    rlVertex3f(x + half, y, z + half);
    rlVertex3f(x - half, y, z + half);
    rlEnd();
}

static inline Color color_f(float r, float g, float b, float a) {
    Color c;
    c.r = (unsigned char)std::clamp((int)(r * 255.0f), 0, 255);
    c.g = (unsigned char)std::clamp((int)(g * 255.0f), 0, 255);
    c.b = (unsigned char)std::clamp((int)(b * 255.0f), 0, 255);
    c.a = (unsigned char)std::clamp((int)(a * 255.0f), 0, 255);
    return c;
}

// ============= Rendering Helpers =============
void render_quad(float x, float y, float w, float h, float r, float g, float b, float a) {
    // DrawRectangleRec (not DrawRectangle) - the latter truncates to int pixel coordinates,
    // which would visibly jitter the many sub-pixel float positions used throughout the HUD/
    // menus/progress bars (bounce/hover animations, fine bar-fill widths, etc.).
    DrawRectangleRec({x, y, w, h}, color_f(r, g, b, a));
}

// Quad 2D texturizado (tile do atlas). Migrado para DrawTexturePro: atlas_uv() continua
// devolvendo o retangulo normalizado (0..1) na mesma convencao "origem embaixo" de sempre
// (ver textures.h) - o unico ajuste necessario aqui e converter esse retangulo normalizado
// para um Rectangle em pixels (que DrawTexturePro exige) com altura NEGATIVA, reproduzindo a
// mesma direcao de amostragem v1->v0 que o codigo antigo usava (glTexCoord2f(u0,v1) no vertice
// de tela de cima, glTexCoord2f(u0,v0) no de baixo) sem precisar mudar a convencao de
// coordenadas do atlas em si (ver o comentario de atlas_uv() em textures.h).
void render_quad_tex(float x, float y, float w, float h, Tile tile, float tint_r, float tint_g, float tint_b, float a) {
    UvRect uv = atlas_uv(tile);
    Texture2D atlas_tex{};
    atlas_tex.id = g_tex_atlas;
    atlas_tex.width = kTextureAtlasSizePx;
    atlas_tex.height = kTextureAtlasSizePx;
    atlas_tex.mipmaps = 1;
    atlas_tex.format = PIXELFORMAT_UNCOMPRESSED_R8G8B8A8;

    Rectangle src;
    src.x = uv.u0 * (float)kTextureAtlasSizePx;
    src.width = (uv.u1 - uv.u0) * (float)kTextureAtlasSizePx;
    src.y = uv.v1 * (float)kTextureAtlasSizePx;
    src.height = -(uv.v1 - uv.v0) * (float)kTextureAtlasSizePx;

    Rectangle dst{x, y, w, h};
    DrawTexturePro(atlas_tex, src, dst, {0.0f, 0.0f}, 0.0f, color_f(tint_r, tint_g, tint_b, a));
}

void render_bar(float x, float y, float w, float h, float pct, float r, float g, float b) {
    render_quad(x, y, w, h, 0.0f, 0.0f, 0.0f, 0.55f);
    render_quad(x + 2.0f, y + 2.0f, (w - 4.0f) * clamp01(pct), h - 4.0f, r, g, b, 0.92f);
}

// ============= Astronaut Rendering =============
void render_circle(float cx, float cy, float radius, float r, float g, float b, float a, int segments) {
    // DrawCircleSector: startAngle/endAngle in degrees, segment count matches the old
    // GL_TRIANGLE_FAN's `segments` fan slices exactly (render_rounded_rect calls this with
    // segments=8 for its deliberately low-poly corners - preserved here).
    DrawCircleSector({cx, cy}, radius, 0.0f, 360.0f, segments, color_f(r, g, b, a));
}

void render_ellipse(float cx, float cy, float rx, float ry, float r, float g, float b, float a, int segments) {
    (void)segments; // DrawEllipse has no segment-count parameter; confirmed safe (see plan).
    DrawEllipse((int)cx, (int)cy, rx, ry, color_f(r, g, b, a));
}

void render_rounded_rect(float x, float y, float w, float h, float radius, float r, float g, float b, float a) {
    float roundness = clamp01(radius / (0.5f * std::min(w, h)));
    Rectangle rec{x, y, w, h};
    DrawRectangleRounded(rec, roundness, 8, color_f(r, g, b, a));
}

// ============= Renderizacao 3D (Estilo Minicraft) =============

// Renderizar outline de um cubo (bordas pretas estilo pixel art)
void render_cube_outline_3d(float x, float y, float z, float size, float line_width) {
    (void)line_width; // Sem equivalente confiavel na raylib (depende de driver) - best-effort.
    Vector3 pos{x, y, z};
    Vector3 sz{size, size, size};
    DrawCubeWiresV(pos, sz, color_f(0.0f, 0.0f, 0.0f, 0.8f));
}

void render_cube_3d(float x, float y, float z, float size, float r, float g, float b, float a, bool outline) {
    float half = size * 0.5f;

    rlBegin(RL_QUADS);
    rlColor4f(r, g, b, a);

    // Face superior (Y+)
    rlVertex3f(x - half, y + half, z - half);
    rlVertex3f(x + half, y + half, z - half);
    rlVertex3f(x + half, y + half, z + half);
    rlVertex3f(x - half, y + half, z + half);

    // Face inferior (Y-)
    rlVertex3f(x - half, y - half, z + half);
    rlVertex3f(x + half, y - half, z + half);
    rlVertex3f(x + half, y - half, z - half);
    rlVertex3f(x - half, y - half, z - half);

    // Face frontal (Z+)
    rlVertex3f(x - half, y - half, z + half);
    rlVertex3f(x + half, y - half, z + half);
    rlVertex3f(x + half, y + half, z + half);
    rlVertex3f(x - half, y + half, z + half);

    // Face traseira (Z-)
    rlVertex3f(x + half, y - half, z - half);
    rlVertex3f(x - half, y - half, z - half);
    rlVertex3f(x - half, y + half, z - half);
    rlVertex3f(x + half, y + half, z - half);

    // Face direita (X+)
    rlVertex3f(x + half, y - half, z + half);
    rlVertex3f(x + half, y - half, z - half);
    rlVertex3f(x + half, y + half, z - half);
    rlVertex3f(x + half, y + half, z + half);

    // Face esquerda (X-)
    rlVertex3f(x - half, y - half, z - half);
    rlVertex3f(x - half, y - half, z + half);
    rlVertex3f(x - half, y + half, z + half);
    rlVertex3f(x - half, y + half, z - half);

    rlEnd();

    // Desenhar outline se solicitado (estilo pixel art)
    if (outline) {
        render_cube_outline_3d(x, y, z, size, 1.0f);
    }
}

// Esfera solida pequena (capacete/juntas do jogador) - ver comentario completo no header.
void render_sphere_3d(float x, float y, float z, float radius, float r, float g, float b, float a,
                       int lat_seg, int lon_seg, float scale_y, float scale_z) {
    // Seno e cosseno uma vez por meridiano: por vertice eram a maior parte do custo do personagem.
    constexpr int kMaxLon = 48;
    float cu[kMaxLon + 1], su[kMaxLon + 1];
    lon_seg = std::min(lon_seg, kMaxLon);
    for (int lon = 0; lon <= lon_seg; ++lon) {
        const float u = (float)lon / (float)lon_seg * 2.0f * kPi;
        cu[lon] = std::cos(u);
        su[lon] = std::sin(u);
    }
    // Normal do elipsoide por vertice: a luz corre redonda mesmo com poucas faces.
    auto put = [&](float nx, float ny, float nz) {
        rlNormal3f(nx, ny / scale_y, nz / scale_z);
        rlVertex3f(x + nx * radius, y + ny * radius * scale_y, z + nz * radius * scale_z);
    };
    rlBegin(RL_QUADS);
    rlColor4f(r, g, b, a);
    // y vai de +radius (topo) a -radius (fundo).
    float y0 = 1.0f, rad0 = 0.0f;
    for (int lat = 1; lat <= lat_seg; ++lat) {
        const float p = (float)lat / (float)lat_seg * kPi, y1 = std::cos(p), rad1 = std::sin(p);
        for (int lon = 0; lon < lon_seg; ++lon) {
            put(cu[lon] * rad0, y0, su[lon] * rad0);
            put(cu[lon + 1] * rad0, y0, su[lon + 1] * rad0);
            put(cu[lon + 1] * rad1, y1, su[lon + 1] * rad1);
            put(cu[lon] * rad1, y1, su[lon] * rad1);
        }
        y0 = y1;
        rad0 = rad1;
    }
    rlEnd();
    rlNormal3f(0.0f, 0.0f, 0.0f);
}

// Escotilha de vidro numa parede cilindrica - ver comentario completo em render_primitives.h.
void render_porthole_3d(Vec3 center, float wall_angle_rad, float glass_radius, float frame_width,
                        float gr, float gg, float gb, float galpha,
                        float fr, float fg, float fb,
                        int segments, int bolts, float glow) {
    if (glass_radius <= 0.0f || segments < 3) return;

    // Base tangente ao cilindro: n = radial pra fora, t = tangente horizontal, up = vertical.
    const float cu = std::cos(wall_angle_rad), su = std::sin(wall_angle_rad);
    const float nx = cu, nz = su;
    const float tx = -su, tz = cu;

    auto pt = [&](float rr, float ang, float out) -> Vec3 {
        float ca = std::cos(ang), sa = std::sin(ang);
        return {center.x + tx * (rr * ca) + nx * out,
                center.y + rr * sa,
                center.z + tz * (rr * ca) + nz * out};
    };

    const float lip = std::max(0.04f, frame_width * 0.38f);

    // --- Vidro, e por cima dele a luz de dentro: brilha por conta propria, na proporcao de `glow`.
    auto disc = [&](float out, float r, float g, float b, float a) {
        const Vec3 c = pt(0.0f, 0.0f, out);
        rlColor4f(r, g, b, a);
        for (int i = 0; i < segments; ++i) {
            const Vec3 r0 = pt(glass_radius, (float)i / (float)segments * 2.0f * kPi, out);
            const Vec3 r1 = pt(glass_radius, (float)(i + 1) / (float)segments * 2.0f * kPi, out);
            rlVertex3f(c.x, c.y, c.z);
            rlVertex3f(r0.x, r0.y, r0.z);
            rlVertex3f(r1.x, r1.y, r1.z);
        }
    };
    rlBegin(RL_TRIANGLES);
    disc(0.0f, gr, gg, gb, galpha);
    if (glow > 0.0f) {
        gfx::Emissive lit;
        disc(0.006f, 1.00f, 0.84f, 0.56f, clamp01(glow));
    }
    rlEnd();

    // --- Aro metalico: anel chato levantado em `lip` + a parede do degrau descendo ate o vidro.
    rlBegin(RL_QUADS);
    for (int i = 0; i < segments; ++i) {
        float a0 = (float)i / (float)segments * 2.0f * kPi;
        float a1 = (float)(i + 1) / (float)segments * 2.0f * kPi;
        Vec3 i0 = pt(glass_radius, a0, lip),               i1 = pt(glass_radius, a1, lip);
        Vec3 o0 = pt(glass_radius + frame_width, a0, lip), o1 = pt(glass_radius + frame_width, a1, lip);
        rlColor4f(fr, fg, fb, 1.0f);
        rlVertex3f(i0.x, i0.y, i0.z); rlVertex3f(o0.x, o0.y, o0.z);
        rlVertex3f(o1.x, o1.y, o1.z); rlVertex3f(i1.x, i1.y, i1.z);

        Vec3 b0 = pt(glass_radius, a0, 0.0f), b1 = pt(glass_radius, a1, 0.0f);
        rlColor4f(fr * 0.7f, fg * 0.7f, fb * 0.7f, 1.0f);
        rlVertex3f(b0.x, b0.y, b0.z); rlVertex3f(i0.x, i0.y, i0.z);
        rlVertex3f(i1.x, i1.y, i1.z); rlVertex3f(b1.x, b1.y, b1.z);
    }
    rlEnd();

    // --- Parafusos no aro.
    if (bolts > 0) {
        float br = glass_radius + frame_width * 0.5f;
        float bs = std::min(0.065f, frame_width * 0.32f);
        rlBegin(RL_QUADS);
        rlColor4f(std::min(1.0f, fr * 1.30f), std::min(1.0f, fg * 1.30f),
                  std::min(1.0f, fb * 1.30f), 1.0f);
        for (int i = 0; i < bolts; ++i) {
            float ang = (float)i / (float)bolts * 2.0f * kPi;
            Vec3 c = pt(br, ang, lip + 0.018f);
            rlVertex3f(c.x - tx * bs, c.y - bs, c.z - tz * bs);
            rlVertex3f(c.x + tx * bs, c.y - bs, c.z + tz * bs);
            rlVertex3f(c.x + tx * bs, c.y + bs, c.z + tz * bs);
            rlVertex3f(c.x - tx * bs, c.y + bs, c.z - tz * bs);
        }
        rlEnd();
    }

    // --- 2 barras cruzadas no vidro (mullion): e' isso que le como "janela de nave/submarino" em
    //     vez de adesivo redondo.
    {
        float hw = std::max(0.020f, glass_radius * 0.045f);
        Vec3 v0 = pt(glass_radius, kPi * 0.5f, 0.012f), v1 = pt(glass_radius, -kPi * 0.5f, 0.012f);
        Vec3 h0 = pt(glass_radius, 0.0f, 0.012f),       h1 = pt(glass_radius, kPi, 0.012f);
        rlBegin(RL_QUADS);
        rlColor4f(fr * 0.72f, fg * 0.72f, fb * 0.72f, 1.0f);
        rlVertex3f(v0.x - tx * hw, v0.y, v0.z - tz * hw);
        rlVertex3f(v0.x + tx * hw, v0.y, v0.z + tz * hw);
        rlVertex3f(v1.x + tx * hw, v1.y, v1.z + tz * hw);
        rlVertex3f(v1.x - tx * hw, v1.y, v1.z - tz * hw);
        rlVertex3f(h0.x, h0.y - hw, h0.z);
        rlVertex3f(h0.x, h0.y + hw, h0.z);
        rlVertex3f(h1.x, h1.y + hw, h1.z);
        rlVertex3f(h1.x, h1.y - hw, h1.z);
        rlEnd();
    }
}

// Renderizar parede vertical texturizada (para laterais do terreno em altura). Fica manual
// (rlgl): geometria de UV customizado por face (parede extrudada entre duas alturas,
// eixo/sinal parametrizado) que nenhum primitivo de alto nivel da raylib cobre. Porte mecanico
// da mesma logica de switch por face, so trocando glBegin/glVertex3f/glColor4f/glTexCoord2f/
// glEnd por rlBegin(RL_QUADS)/rlVertex3f/rlColor4f/rlTexCoord2f/rlEnd.
void render_wall_3d_tex(WallFace face, float x, float z, float y0, float y1, Tile tile,
                         float tint_r, float tint_g, float tint_b, float a, float shade,
                         bool flat, float glow) {
    if (y1 <= y0) return;
    constexpr float half = 0.5f;
    UvRect uv = atlas_uv(tile);
    if (flat) {
        // Colapsa o retangulo pro seu proprio centro - os 4 rlTexCoord2f abaixo (u0,v0/u1,v0/
        // u1,v1/u0,v1) todos caem no MESMO texel, entao a face inteira vira uma cor solida
        // (sem gradiente de textura nenhum pra "tremer" numa faixa fina de poucos pixels).
        float cu = (uv.u0 + uv.u1) * 0.5f;
        float cv = (uv.v0 + uv.v1) * 0.5f;
        uv.u0 = uv.u1 = cu;
        uv.v0 = uv.v1 = cv;
    }
    uv.u0 += gfx::emissive_u(glow);
    uv.u1 += gfx::emissive_u(glow);

    rlColor4f(tint_r * shade, tint_g * shade, tint_b * shade, a);
    rlBegin(RL_QUADS);
    switch (face) {
        case WallFace::XPos: {
            // Original: render_wall_3d_tex_xpos
            float xf = x + half;
            float z0 = z - half;
            float z1 = z + half;
            rlTexCoord2f(uv.u0, uv.v0); rlVertex3f(xf, y0, z0);
            rlTexCoord2f(uv.u1, uv.v0); rlVertex3f(xf, y0, z1);
            rlTexCoord2f(uv.u1, uv.v1); rlVertex3f(xf, y1, z1);
            rlTexCoord2f(uv.u0, uv.v1); rlVertex3f(xf, y1, z0);
            break;
        }
        case WallFace::XNeg: {
            // Original: render_wall_3d_tex_xneg
            float xf = x - half;
            float z0 = z - half;
            float z1 = z + half;
            rlTexCoord2f(uv.u0, uv.v0); rlVertex3f(xf, y0, z1);
            rlTexCoord2f(uv.u1, uv.v0); rlVertex3f(xf, y0, z0);
            rlTexCoord2f(uv.u1, uv.v1); rlVertex3f(xf, y1, z0);
            rlTexCoord2f(uv.u0, uv.v1); rlVertex3f(xf, y1, z1);
            break;
        }
        case WallFace::ZPos: {
            // Original: render_wall_3d_tex_zpos
            float zf = z + half;
            float x0 = x - half;
            float x1 = x + half;
            rlTexCoord2f(uv.u0, uv.v0); rlVertex3f(x0, y0, zf);
            rlTexCoord2f(uv.u1, uv.v0); rlVertex3f(x1, y0, zf);
            rlTexCoord2f(uv.u1, uv.v1); rlVertex3f(x1, y1, zf);
            rlTexCoord2f(uv.u0, uv.v1); rlVertex3f(x0, y1, zf);
            break;
        }
        case WallFace::ZNeg: {
            // Original: render_wall_3d_tex_zneg
            float zf = z - half;
            float x0 = x - half;
            float x1 = x + half;
            rlTexCoord2f(uv.u0, uv.v0); rlVertex3f(x1, y0, zf);
            rlTexCoord2f(uv.u1, uv.v0); rlVertex3f(x0, y0, zf);
            rlTexCoord2f(uv.u1, uv.v1); rlVertex3f(x0, y1, zf);
            rlTexCoord2f(uv.u0, uv.v1); rlVertex3f(x1, y1, zf);
            break;
        }
    }
    rlEnd();
}

// Ver comentario da declaracao em render_primitives.h.
void render_airlock_hatch_3d(Vec3 center, float wall_angle_rad, float radius, float glow) {
    float nx = std::cos(wall_angle_rad), nz = std::sin(wall_angle_rad);
    // 1) Chapa externa: clara, aro metalico, 16 parafusos.
    render_porthole_3d(center, wall_angle_rad, radius, radius * 0.22f,
                       0.80f, 0.81f, 0.84f, 1.0f,
                       0.62f, 0.64f, 0.68f, 22, 16, 0.0f);
    // 2) Disco interno: ESCURO, saliente, com aro proprio e as barras cruzadas.
    Vec3 leaf{center.x + nx * (radius * 0.05f), center.y, center.z + nz * (radius * 0.05f)};
    render_porthole_3d(leaf, wall_angle_rad, radius * 0.68f, radius * 0.10f,
                       0.30f, 0.33f, 0.38f, 1.0f,
                       0.55f, 0.57f, 0.62f, 20, 12, glow);
}

// Ver comentario da declaracao em render_primitives.h.
void render_chamfered_box_3d(Vec3 center, float sx, float sy, float sz, float yaw_rad,
                             float r, float g, float b, float a) {
    const float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;
    // Chanfro proporcional a menor meia-dimensao, com teto absoluto. Numa placa de 0.02 de
    // espessura um chanfro proporcional as OUTRAS dimensoes comeria a placa inteira.
    float c = 0.30f * std::min(hx, std::min(hy, hz));
    if (c > 0.055f) c = 0.055f;
    if (c <= 0.0005f) {   // peca fina demais para chanfrar: cai na caixa normal, sem custo extra
        render_box_oriented_3d(center, sx, sy, sz, yaw_rad, r, g, b, a);
        return;
    }

    const float cs = std::cos(yaw_rad), sn = std::sin(yaw_rad);
    // Mesma base local de render_box_oriented_3d: frente = (sn, cos), direita = (cs, -sn).
    auto W = [&](float lx, float ly, float lz) {
        return Vec3{center.x + sn * lz + cs * lx, center.y + ly, center.z + cs * lz - sn * lx};
    };

    // Os 3 vertices de cada canto, um por face que ali se encontra.
    auto PX = [&](float i, float j, float k) { return W(i * hx, j * (hy - c), k * (hz - c)); };
    auto PY = [&](float i, float j, float k) { return W(i * (hx - c), j * hy, k * (hz - c)); };
    auto PZ = [&](float i, float j, float k) { return W(i * (hx - c), j * (hy - c), k * hz); };

    rlBegin(RL_QUADS);
    rlColor4f(r, g, b, a);
    auto quad = [&](const Vec3& p0, const Vec3& p1, const Vec3& p2, const Vec3& p3) {
        rlVertex3f(p0.x, p0.y, p0.z); rlVertex3f(p1.x, p1.y, p1.z);
        rlVertex3f(p2.x, p2.y, p2.z); rlVertex3f(p3.x, p3.y, p3.z);
    };

    // --- 6 faces principais, cada uma um quadrado recuado de c nas duas direcoes do plano ---
    for (int axis = 0; axis < 3; ++axis) {
        for (int sgn = 0; sgn < 2; ++sgn) {
            const float s0 = (sgn == 0) ? 1.0f : -1.0f;
            Vec3 q[4];
            for (int n = 0; n < 4; ++n) {
                const float u = (n == 0 || n == 3) ? -1.0f : 1.0f;
                const float v = (n < 2) ? -1.0f : 1.0f;
                if (axis == 0)      q[n] = PX(s0, u, v);
                else if (axis == 1) q[n] = PY(u, s0, v);
                else                q[n] = PZ(u, v, s0);
            }
            quad(q[0], q[1], q[2], q[3]);
        }
    }

    // --- 12 arestas chanfradas ---
    // Cada aresta une duas faces e corre ao longo do terceiro eixo. Os 4 vertices sao os dois
    // pontos de face nas duas pontas da aresta.
    for (int pair = 0; pair < 3; ++pair) {
        for (int sa = 0; sa < 2; ++sa) {
            for (int sb = 0; sb < 2; ++sb) {
                const float a0 = (sa == 0) ? 1.0f : -1.0f;
                const float b0 = (sb == 0) ? 1.0f : -1.0f;
                Vec3 e0, e1, e2, e3;
                if (pair == 0) {          // faces X e Y, aresta ao longo de Z
                    e0 = PX(a0, b0,  1.0f); e1 = PY(a0, b0,  1.0f);
                    e2 = PY(a0, b0, -1.0f); e3 = PX(a0, b0, -1.0f);
                } else if (pair == 1) {   // faces X e Z, aresta ao longo de Y
                    e0 = PX(a0,  1.0f, b0); e1 = PZ(a0,  1.0f, b0);
                    e2 = PZ(a0, -1.0f, b0); e3 = PX(a0, -1.0f, b0);
                } else {                  // faces Y e Z, aresta ao longo de X
                    e0 = PY( 1.0f, a0, b0); e1 = PZ( 1.0f, a0, b0);
                    e2 = PZ(-1.0f, a0, b0); e3 = PY(-1.0f, a0, b0);
                }
                quad(e0, e1, e2, e3);
            }
        }
    }

    // --- 8 cantos, como quad de vertice repetido (ver a nota do header sobre nao trocar modo) ---
    for (int i = 0; i < 8; ++i) {
        const float ix = (i & 1) ? -1.0f : 1.0f;
        const float iy = (i & 2) ? -1.0f : 1.0f;
        const float iz = (i & 4) ? -1.0f : 1.0f;
        const Vec3 px = PX(ix, iy, iz), py = PY(ix, iy, iz), pz = PZ(ix, iy, iz);
        quad(px, py, pz, pz);
    }
    rlEnd();
}

void render_box_oriented_3d(Vec3 center, float sx, float sy, float sz, float yaw_rad,
                            float r, float g, float b, float a) {
    float cs = std::cos(yaw_rad), sn = std::sin(yaw_rad);
    // Base local: frente = (sn, cos), direita = (cs, -sn) - a mesma do corpo do personagem.
    float rx = cs * (sx * 0.5f), rz = -sn * (sx * 0.5f);
    float fx = sn * (sz * 0.5f), fz = cs * (sz * 0.5f);
    float hy = sy * 0.5f;

    // 8 cantos: [frente/tras][direita/esquerda][topo/baixo]
    auto V = [&](float f, float rr, float u) {
        return Vec3{center.x + fx * f + rx * rr, center.y + hy * u, center.z + fz * f + rz * rr};
    };
    Vec3 ftr = V( 1.0f,  1.0f,  1.0f), ftl = V( 1.0f, -1.0f,  1.0f);
    Vec3 fbr = V( 1.0f,  1.0f, -1.0f), fbl = V( 1.0f, -1.0f, -1.0f);
    Vec3 btr = V(-1.0f,  1.0f,  1.0f), btl = V(-1.0f, -1.0f,  1.0f);
    Vec3 bbr = V(-1.0f,  1.0f, -1.0f), bbl = V(-1.0f, -1.0f, -1.0f);

    rlBegin(RL_QUADS);
    rlColor4f(r, g, b, a);
    // Topo
    rlVertex3f(btl.x, btl.y, btl.z); rlVertex3f(btr.x, btr.y, btr.z);
    rlVertex3f(ftr.x, ftr.y, ftr.z); rlVertex3f(ftl.x, ftl.y, ftl.z);
    // Fundo
    rlVertex3f(fbl.x, fbl.y, fbl.z); rlVertex3f(fbr.x, fbr.y, fbr.z);
    rlVertex3f(bbr.x, bbr.y, bbr.z); rlVertex3f(bbl.x, bbl.y, bbl.z);
    // Frente
    rlVertex3f(fbl.x, fbl.y, fbl.z); rlVertex3f(fbr.x, fbr.y, fbr.z);
    rlVertex3f(ftr.x, ftr.y, ftr.z); rlVertex3f(ftl.x, ftl.y, ftl.z);
    // Tras
    rlVertex3f(bbr.x, bbr.y, bbr.z); rlVertex3f(bbl.x, bbl.y, bbl.z);
    rlVertex3f(btl.x, btl.y, btl.z); rlVertex3f(btr.x, btr.y, btr.z);
    // Direita
    rlVertex3f(fbr.x, fbr.y, fbr.z); rlVertex3f(bbr.x, bbr.y, bbr.z);
    rlVertex3f(btr.x, btr.y, btr.z); rlVertex3f(ftr.x, ftr.y, ftr.z);
    // Esquerda
    rlVertex3f(bbl.x, bbl.y, bbl.z); rlVertex3f(fbl.x, fbl.y, fbl.z);
    rlVertex3f(ftl.x, ftl.y, ftl.z); rlVertex3f(btl.x, btl.y, btl.z);
    rlEnd();
}

// Ver comentario da declaracao em render_primitives.h.
void render_box_tilted_3d(Vec3 center, float sx, float sy, float sz, float yaw_rad, float pitch_rad,
                          float r, float g, float b, float a) {
    float cy = std::cos(yaw_rad), sy_ = std::sin(yaw_rad);
    float cp = std::cos(pitch_rad), sp = std::sin(pitch_rad);

    // Base local: direita (nao afetada pelo pitch), frente e cima giradas pelo pitch em volta da
    // direita. Mesma convencao de frente/direita de render_box_oriented_3d.
    Vec3 right = { cy, 0.0f, -sy_ };
    Vec3 fwd   = { sy_ * cp, sp, cy * cp };
    Vec3 up    = { -sy_ * sp, cp, -cy * sp };

    float hx = sx * 0.5f, hy = sy * 0.5f, hz = sz * 0.5f;

    auto V = [&](float f, float rr, float u) {
        return Vec3{ center.x + fwd.x * (hz * f) + right.x * (hx * rr) + up.x * (hy * u),
                     center.y + fwd.y * (hz * f) + right.y * (hx * rr) + up.y * (hy * u),
                     center.z + fwd.z * (hz * f) + right.z * (hx * rr) + up.z * (hy * u) };
    };
    Vec3 ftr = V( 1.0f,  1.0f,  1.0f), ftl = V( 1.0f, -1.0f,  1.0f);
    Vec3 fbr = V( 1.0f,  1.0f, -1.0f), fbl = V( 1.0f, -1.0f, -1.0f);
    Vec3 btr = V(-1.0f,  1.0f,  1.0f), btl = V(-1.0f, -1.0f,  1.0f);
    Vec3 bbr = V(-1.0f,  1.0f, -1.0f), bbl = V(-1.0f, -1.0f, -1.0f);

    rlBegin(RL_QUADS);
    rlColor4f(r, g, b, a);
    rlVertex3f(btl.x, btl.y, btl.z); rlVertex3f(btr.x, btr.y, btr.z);
    rlVertex3f(ftr.x, ftr.y, ftr.z); rlVertex3f(ftl.x, ftl.y, ftl.z);
    rlVertex3f(fbl.x, fbl.y, fbl.z); rlVertex3f(fbr.x, fbr.y, fbr.z);
    rlVertex3f(bbr.x, bbr.y, bbr.z); rlVertex3f(bbl.x, bbl.y, bbl.z);
    rlVertex3f(fbl.x, fbl.y, fbl.z); rlVertex3f(fbr.x, fbr.y, fbr.z);
    rlVertex3f(ftr.x, ftr.y, ftr.z); rlVertex3f(ftl.x, ftl.y, ftl.z);
    rlVertex3f(bbr.x, bbr.y, bbr.z); rlVertex3f(bbl.x, bbl.y, bbl.z);
    rlVertex3f(btl.x, btl.y, btl.z); rlVertex3f(btr.x, btr.y, btr.z);
    rlVertex3f(fbr.x, fbr.y, fbr.z); rlVertex3f(bbr.x, bbr.y, bbr.z);
    rlVertex3f(btr.x, btr.y, btr.z); rlVertex3f(ftr.x, ftr.y, ftr.z);
    rlVertex3f(bbl.x, bbl.y, bbl.z); rlVertex3f(fbl.x, fbl.y, fbl.z);
    rlVertex3f(ftl.x, ftl.y, ftl.z); rlVertex3f(btl.x, btl.y, btl.z);
    rlEnd();
}

void render_cube_3d_tex(float x, float y, float z, float size, Tile top, Tile side, Tile bottom,
                        float tint_r, float tint_g, float tint_b, float a, uint8_t faces) {
    float half = size * 0.5f;

    UvRect uv_top = atlas_uv(top);
    UvRect uv_side = atlas_uv(side);
    UvRect uv_bottom = atlas_uv(bottom);

    rlBegin(RL_QUADS);

    // Top (Y+)
    if (faces & kFaceTop) {
        rlColor4f(tint_r, tint_g, tint_b, a);
        rlTexCoord2f(uv_top.u0, uv_top.v1); rlVertex3f(x - half, y + half, z - half);
        rlTexCoord2f(uv_top.u1, uv_top.v1); rlVertex3f(x + half, y + half, z - half);
        rlTexCoord2f(uv_top.u1, uv_top.v0); rlVertex3f(x + half, y + half, z + half);
        rlTexCoord2f(uv_top.u0, uv_top.v0); rlVertex3f(x - half, y + half, z + half);
    }

    // Bottom (Y-)
    if (faces & kFaceBottom) {
        rlColor4f(tint_r, tint_g, tint_b, a);
        rlTexCoord2f(uv_bottom.u0, uv_bottom.v0); rlVertex3f(x - half, y - half, z + half);
        rlTexCoord2f(uv_bottom.u1, uv_bottom.v0); rlVertex3f(x + half, y - half, z + half);
        rlTexCoord2f(uv_bottom.u1, uv_bottom.v1); rlVertex3f(x + half, y - half, z - half);
        rlTexCoord2f(uv_bottom.u0, uv_bottom.v1); rlVertex3f(x - half, y - half, z - half);
    }

    // Front (Z+)
    if (faces & kFaceZPos) {
        rlColor4f(tint_r, tint_g, tint_b, a);
        rlTexCoord2f(uv_side.u0, uv_side.v0); rlVertex3f(x - half, y - half, z + half);
        rlTexCoord2f(uv_side.u1, uv_side.v0); rlVertex3f(x + half, y - half, z + half);
        rlTexCoord2f(uv_side.u1, uv_side.v1); rlVertex3f(x + half, y + half, z + half);
        rlTexCoord2f(uv_side.u0, uv_side.v1); rlVertex3f(x - half, y + half, z + half);
    }

    // Back (Z-)
    if (faces & kFaceZNeg) {
        rlColor4f(tint_r, tint_g, tint_b, a);
        rlTexCoord2f(uv_side.u0, uv_side.v0); rlVertex3f(x + half, y - half, z - half);
        rlTexCoord2f(uv_side.u1, uv_side.v0); rlVertex3f(x - half, y - half, z - half);
        rlTexCoord2f(uv_side.u1, uv_side.v1); rlVertex3f(x - half, y + half, z - half);
        rlTexCoord2f(uv_side.u0, uv_side.v1); rlVertex3f(x + half, y + half, z - half);
    }

    // Left (X-)
    if (faces & kFaceXNeg) {
        rlColor4f(tint_r, tint_g, tint_b, a);
        rlTexCoord2f(uv_side.u0, uv_side.v0); rlVertex3f(x - half, y - half, z - half);
        rlTexCoord2f(uv_side.u1, uv_side.v0); rlVertex3f(x - half, y - half, z + half);
        rlTexCoord2f(uv_side.u1, uv_side.v1); rlVertex3f(x - half, y + half, z + half);
        rlTexCoord2f(uv_side.u0, uv_side.v1); rlVertex3f(x - half, y + half, z - half);
    }

    // Right (X+)
    if (faces & kFaceXPos) {
        rlColor4f(tint_r, tint_g, tint_b, a);
        rlTexCoord2f(uv_side.u0, uv_side.v0); rlVertex3f(x + half, y - half, z + half);
        rlTexCoord2f(uv_side.u1, uv_side.v0); rlVertex3f(x + half, y - half, z - half);
        rlTexCoord2f(uv_side.u1, uv_side.v1); rlVertex3f(x + half, y + half, z - half);
        rlTexCoord2f(uv_side.u0, uv_side.v1); rlVertex3f(x + half, y + half, z + half);
    }

    rlEnd();
}

void render_plane_3d_tex(float x, float y, float z, float size, Tile tile,
                         float tint_r, float tint_g, float tint_b, float a, float glow) {
    float half = size * 0.5f;
    UvRect uv = atlas_uv(tile);
    const float glow_u = glow > 0.0f ? gfx::emissive_u(glow) : 0.0f;
    uv.u0 += glow_u;
    uv.u1 += glow_u;
    rlColor4f(tint_r, tint_g, tint_b, a);
    rlBegin(RL_QUADS);
    rlTexCoord2f(uv.u0, uv.v0); rlVertex3f(x - half, y, z - half);
    rlTexCoord2f(uv.u1, uv.v0); rlVertex3f(x + half, y, z - half);
    rlTexCoord2f(uv.u1, uv.v1); rlVertex3f(x + half, y, z + half);
    rlTexCoord2f(uv.u0, uv.v1); rlVertex3f(x - half, y, z + half);
    rlEnd();
}

void render_light_column_3d(Vec3 base, float height, float half_width, float halo_radius,
                            float r, float g, float b, float a) {
    const float top = base.y + height, half_top = half_width*0.5f;
    rlBegin(RL_QUADS);
    for (int axis = 0; axis < 2; ++axis) {      // duas tiras cruzadas: tem volume de qualquer angulo
        const float ax = axis == 0 ? 1.0f : 0.0f, az = 1.0f - ax;
        rlColor4f(r, g, b, a);
        rlVertex3f(base.x - ax*half_width, base.y, base.z - az*half_width);
        rlVertex3f(base.x + ax*half_width, base.y, base.z + az*half_width);
        rlColor4f(r, g, b, a*0.15f);
        rlVertex3f(base.x + ax*half_top, top, base.z + az*half_top);
        rlVertex3f(base.x - ax*half_top, top, base.z - az*half_top);
    }
    rlEnd();
    rlBegin(RL_TRIANGLES);
    for (int i = 0; i < 16; ++i) {
        const float a0 = (float)i*(2.0f*kPi/16.0f), a1 = (float)(i + 1)*(2.0f*kPi/16.0f);
        rlColor4f(r, g, b, a*0.55f);
        rlVertex3f(base.x, base.y + 0.06f, base.z);
        rlColor4f(r, g, b, 0.0f);
        rlVertex3f(base.x + std::cos(a0)*halo_radius, base.y + 0.06f, base.z + std::sin(a0)*halo_radius);
        rlVertex3f(base.x + std::cos(a1)*halo_radius, base.y + 0.06f, base.z + std::sin(a1)*halo_radius);
    }
    rlEnd();
}
