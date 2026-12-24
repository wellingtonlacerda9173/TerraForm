#include "campaign/campaign_props.h"

#include "campaign/campaign_state.h"
#include "game_clock.h"
#include "game_state.h"
#include "math_core.h"
#include "player_physics.h"
#include "render_primitives.h"
#include "rlgl.h"
#include "terrain_surface.h"
#include "world.h"

#include <cmath>

extern int g_base_x, g_base_y;

namespace {

using campaign::Site;

struct Rgb { float r, g, b; };
constexpr Rgb kHull{0.80f, 0.79f, 0.75f}, kDark{0.17f, 0.18f, 0.20f}, kBurn{0.25f, 0.21f, 0.19f}, kSteel{0.46f, 0.48f, 0.51f},
              kOrange{0.88f, 0.42f, 0.13f}, kAmber{1.0f, 0.62f, 0.20f}, kRed{1.0f, 0.20f, 0.14f}, kCool{0.62f, 0.90f, 1.0f},
              kWarm{1.0f, 0.90f, 0.70f};

// Um objeto assentado no chao: as pecas sao dadas em metros a partir do pe' dele.
// `right` aponta para a direita da frente; a frente e' (sin yaw, cos yaw), como o resto do jogo.
class Placed {
public:
    Placed(Site site, float yaw) : m_yaw(yaw), m_sin(std::sin(yaw)), m_cos(std::cos(yaw)) {
        const campaign::SitePos at = campaign::site(site);
        m_x = (float)at.x;
        m_z = (float)at.z;
        m_y = at.valid() && g_world->in_bounds(at.x, at.z) ? terrain_surface_y(*g_world, m_x, m_z) : 0.0f;
    }
    Vec3 at(float right, float up, float front) const {
        return {m_x + right * m_cos + front * m_sin, m_y + up, m_z - right * m_sin + front * m_cos};
    }
    void box(float right, float up, float front, float sx, float sy, float sz, Rgb c, float turn = 0.0f) const {
        render_chamfered_box_3d(at(right, up, front), sx, sy, sz, m_yaw + turn, c.r, c.g, c.b);
    }
    void lamp(float right, float up, float front, float sx, float sy, float sz, Rgb c, float level) const {
        const gfx::Emissive glow(level);
        box(right, up, front, sx, sy, sz, c);
    }
    void ball(float right, float up, float front, float radius, Rgb c, float squash = 1.0f) const {
        const Vec3 p = at(right, up, front);
        render_sphere_3d(p.x, p.y, p.z, radius, c.r, c.g, c.b, 1.0f, 8, 14, squash);
    }
    void halo(float right, float up, float front, float radius, Rgb c, float alpha) const {
        render_glow_disc_3d(at(right, up, front), radius, c.r, c.g, c.b, alpha, 14);
    }
    bool visible(float radius) const { return gfx::visible({m_x, m_y + 1.0f, m_z}, radius); }

private:
    float m_x = 0, m_y = 0, m_z = 0, m_yaw, m_sin, m_cos;
};

float facing_base(Site site) {
    const campaign::SitePos at = campaign::site(site);
    return std::atan2((float)g_base_x - at.x, (float)g_base_y - at.z);
}

float alarm_pulse() { return 0.35f + 0.65f * std::fabs(std::sin((float)game_time() * 3.4f)); }

// Capsula conica de pouso, tombada de leve, com a escotilha aberta e o painel do alarme do lado de fora.
void draw_lander(const Placed& o, bool transparent) {
    const bool ringing = campaign::alarm() > 0.0f;
    const Rgb light = ringing ? kRed : kCool;
    const float level = ringing ? alarm_pulse() : 0.45f;
    if (transparent) {
        o.halo(0.0f, 3.05f, 0.0f, 0.9f, light, 0.55f * level);
        o.halo(1.25f, 1.25f, -1.52f, 0.5f, light, 0.45f * level);
        return;
    }
    constexpr int kSides = 8;
    for (int i = 0; i < kSides; ++i) {
        const float a = 2.0f * kPi * (float)i / kSides, s = std::sin(a), c = std::cos(a);
        const bool hatch = i == 4;      // a face de tras fica aberta: foi por ela que o jogador saiu
        const Rgb skin = i % 3 == 1 ? kBurn : kHull;
        o.box(s * 1.48f, 0.42f, c * 1.48f, 1.22f, 0.62f, 0.26f, kBurn, a);
        if (!hatch) o.box(s * 1.26f, 1.20f, c * 1.26f, 1.04f, 1.05f, 0.22f, skin, a);
        o.box(s * 0.92f, 2.05f, c * 0.92f, 0.78f, 0.80f, 0.20f, i % 4 == 2 ? kOrange : kHull, a);
    }
    o.box(0.0f, 1.15f, 0.1f, 1.7f, 1.5f, 1.5f, kDark);                        // interior no escuro
    o.box(0.0f, 2.56f, 0.0f, 1.10f, 0.26f, 1.10f, kSteel);
    o.box(-1.35f, 0.16f, -2.15f, 1.05f, 0.10f, 1.05f, kHull, 0.5f);           // a porta, caida no chao
    for (int i = 0; i < 3; ++i) {                                             // pernas abertas pelo impacto
        const float a = 2.0f * kPi * (float)i / 3.0f + 0.5f;
        o.box(std::sin(a) * 1.95f, 0.34f, std::cos(a) * 1.95f, 0.16f, 0.60f, 0.90f, kSteel, a);
        o.box(std::sin(a) * 2.35f, 0.07f, std::cos(a) * 2.35f, 0.56f, 0.12f, 0.56f, kSteel, a);
    }
    o.box(1.25f, 1.20f, -1.40f, 0.52f, 0.72f, 0.18f, kDark);                  // painel do alarme
    o.lamp(1.25f, 1.26f, -1.51f, 0.38f, 0.42f, 0.04f, light, level);
    o.box(0.0f, 2.78f, 0.0f, 0.16f, 0.26f, 0.16f, kDark);
    o.lamp(0.0f, 3.02f, 0.0f, 0.24f, 0.24f, 0.24f, light, level);
    o.box(2.7f, 0.10f, 1.1f, 0.9f, 0.16f, 0.5f, kBurn, 0.9f);                 // lascas em volta
    o.box(-2.6f, 0.08f, 0.7f, 0.6f, 0.12f, 0.8f, kHull, 2.1f);
}

// Caixa da Aurora: fechada, com a faixa acesa; aberta, com a tampa para tras e apagada.
void draw_crate(const Placed& o, bool opened, bool transparent) {
    if (transparent) {
        if (!opened) o.halo(0.0f, 0.55f, 0.36f, 0.75f, kAmber, 0.45f);
        return;
    }
    o.box(0.0f, 0.34f, 0.0f, 1.12f, 0.52f, 0.68f, kSteel);
    o.box(-0.44f, 0.34f, 0.0f, 0.12f, 0.58f, 0.74f, kOrange);
    o.box(0.44f, 0.34f, 0.0f, 0.12f, 0.58f, 0.74f, kOrange);
    if (opened) {
        o.box(0.0f, 0.58f, 0.0f, 0.96f, 0.05f, 0.52f, kDark);
        o.box(0.0f, 0.82f, -0.40f, 1.12f, 0.60f, 0.10f, kSteel);
    } else {
        o.box(0.0f, 0.66f, 0.0f, 1.12f, 0.12f, 0.68f, kSteel);
        o.lamp(0.0f, 0.52f, 0.36f, 0.56f, 0.09f, 0.04f, kAmber, 0.9f);
    }
}

// Capsula de carga: cilindro deitado com paraquedas murcho atras.
void draw_cargo(const Placed& o, bool opened, bool transparent) {
    if (transparent) {
        if (!opened) o.halo(0.0f, 0.95f, 1.18f, 0.9f, kAmber, 0.45f);
        return;
    }
    o.box(0.0f, 0.78f, 0.0f, 1.36f, 1.36f, 1.90f, kHull);
    for (const float front : {-0.80f, 0.0f, 0.80f}) o.box(0.0f, 0.78f, front, 1.48f, 1.48f, 0.16f, kOrange);
    o.box(0.0f, 0.78f, 1.02f, 1.02f, 1.02f, 0.12f, opened ? kDark : kSteel);
    if (opened) o.box(1.05f, 0.52f, 1.25f, 1.00f, 1.00f, 0.10f, kSteel, 1.1f);
    else o.lamp(0.0f, 0.95f, 1.10f, 0.46f, 0.12f, 0.05f, kAmber, 0.9f);
    o.ball(-0.7f, 0.10f, -2.3f, 1.05f, kOrange, 0.28f);
    o.ball(0.7f, 0.08f, -2.8f, 0.85f, kHull, 0.26f);
}

// Console ao lado da eclusa: ambar quando a base esta' sem energia, frio quando voltou.
void draw_panel(const Placed& o, bool transparent) {
    const bool on = campaign::base_powered();
    const Rgb light = on ? kCool : kAmber;
    const float level = on ? 0.6f : 0.45f + 0.35f * std::fabs(std::sin((float)game_time() * 1.8f));
    if (transparent) {
        o.halo(0.0f, 1.22f, 0.20f, 0.65f, light, 0.40f * level);
        return;
    }
    o.box(0.0f, 0.10f, 0.0f, 0.86f, 0.20f, 0.60f, kDark);
    o.box(0.0f, 0.62f, -0.04f, 0.56f, 0.92f, 0.34f, kSteel);
    o.box(0.0f, 1.22f, 0.02f, 0.86f, 0.56f, 0.22f, kHull);
    o.lamp(0.0f, 1.24f, 0.14f, 0.66f, 0.36f, 0.04f, light, level);
    o.box(0.30f, 0.78f, 0.17f, 0.10f, 0.26f, 0.12f, kOrange);
}

void draw_post(const Placed& o, bool lit, bool transparent) {
    if (transparent) {
        if (lit) o.halo(0.0f, 4.35f, 0.42f, 1.7f, kWarm, 0.55f);
        return;
    }
    o.box(0.0f, 0.16f, 0.0f, 0.78f, 0.32f, 0.78f, kDark);
    o.box(0.0f, 2.30f, 0.0f, 0.18f, 4.20f, 0.18f, kSteel);
    o.box(0.0f, 1.20f, 0.14f, 0.36f, 0.50f, 0.18f, kOrange);
    o.box(0.0f, 4.42f, 0.22f, 0.22f, 0.12f, 0.70f, kSteel);
    o.box(0.0f, 4.42f, 0.46f, 0.80f, 0.20f, 0.36f, kDark);
    if (lit) o.lamp(0.0f, 4.30f, 0.46f, 0.66f, 0.06f, 0.26f, kWarm, 1.0f);
    else o.box(0.0f, 4.30f, 0.46f, 0.66f, 0.06f, 0.26f, kBurn);
}

// A caixa-preta e' laranja, como as de verdade, presa a um suporte arrancado do casco.
void draw_black_box(const Placed& o, bool taken, bool transparent) {
    if (transparent) {
        if (!taken) o.halo(0.0f, 0.92f, 0.32f, 0.7f, kRed, 0.45f * alarm_pulse());
        return;
    }
    o.box(0.0f, 0.24f, 0.0f, 1.10f, 0.48f, 0.70f, kBurn);
    o.box(-0.62f, 0.60f, -0.10f, 0.14f, 1.10f, 0.60f, kHull, 0.2f);
    if (taken) {
        o.box(0.0f, 0.50f, 0.0f, 0.62f, 0.06f, 0.42f, kDark);
        return;
    }
    o.box(0.0f, 0.74f, 0.0f, 0.66f, 0.50f, 0.46f, kOrange);
    o.box(0.0f, 0.74f, 0.0f, 0.70f, 0.10f, 0.50f, kHull);
    o.lamp(0.0f, 0.92f, 0.25f, 0.18f, 0.08f, 0.04f, kRed, alarm_pulse());
}

// Um pedaco da fuselagem da Aurora, meio enterrado: casco em arco, cavernas a' mostra e a ala C rasgada.
void draw_hull_section(const Placed& o) {
    constexpr float kBack = -4.6f, kRadius = 2.7f;
    constexpr int kRings = 5, kPlates = 7;
    for (int ring = 0; ring < kRings; ++ring) {
        const float right = -4.4f + 2.2f * (float)ring;
        for (int i = 0; i < kPlates; ++i) {
            const bool torn = (ring == 0 && i > 3) || (ring == 4 && i < 3) || (ring == 2 && i == 5);
            const float a = kPi * ((float)i + 0.5f) / kPlates;             // 0 = frente, pi = costas
            const float front = kBack + std::cos(a) * kRadius, up = std::sin(a) * kRadius - 0.35f;
            const Rgb skin = (ring + i) % 5 == 0 ? kBurn : ring == 1 ? kOrange : kHull;
            if (!torn) o.box(right, up, front, 2.05f, 0.34f + 0.80f * std::fabs(std::cos(a)), 0.34f + 0.80f * std::sin(a), skin);
            o.box(right + 1.08f, up, front, 0.16f, 0.55f + 0.70f * std::fabs(std::cos(a)), 0.55f + 0.70f * std::sin(a), kDark);
        }
    }
    o.box(0.0f, 0.10f, kBack, 9.4f, 0.24f, 4.2f, kDark);                   // o piso da ala
    for (int i = 0; i < 4; ++i) {                                           // bercos das capsulas, vazios
        const float right = -3.1f + 2.1f * (float)i;
        o.box(right, 0.55f, kBack - 0.9f, 0.90f, 0.70f, 1.60f, kSteel, i == 2 ? 0.25f : 0.0f);
        o.box(right, 0.94f, kBack - 0.9f, 0.66f, 0.10f, 1.30f, kDark, i == 2 ? 0.25f : 0.0f);
    }
    o.box(5.6f, 0.12f, kBack + 2.4f, 1.6f, 0.18f, 0.9f, kHull, 0.7f);
    o.box(-5.9f, 0.10f, kBack + 1.0f, 1.1f, 0.16f, 1.4f, kBurn, 2.0f);
}

struct Solid { Site site; float radius; float right = 0.0f, front = 0.0f; };
constexpr Solid kHullSection[] = {{Site::Aurora, 2.3f, -3.6f, -4.6f}, {Site::Aurora, 2.3f, -1.2f, -4.6f},
                                  {Site::Aurora, 2.3f, 1.2f, -4.6f}, {Site::Aurora, 2.3f, 3.6f, -4.6f}};
constexpr Solid kSolids[] = {{Site::Lander, 1.95f}, {Site::Cargo, 1.15f}, {Site::Panel, 0.55f}, {Site::Supplies, 0.75f},
                             {Site::Weapon, 0.75f}, {Site::Aurora, 0.75f}, {Site::AuroraCrate, 0.75f},
                             {Site::Post1, 0.45f}, {Site::Post2, 0.45f}, {Site::Post3, 0.45f}};

// Em mundo antigo o modulo, a caixa da pistola e a de suprimentos nunca cairam.
bool standing(Site site) {
    if (!campaign::site(site).valid()) return false;
    switch (site) {
        case Site::Lander: case Site::Weapon: return campaign::has(campaign::kCrashSite);
        case Site::Supplies: return campaign::has(campaign::kCrashSite) || campaign::crate_ready();
        default: return true;
    }
}

}  // namespace

void campaign_props_draw(gfx::Pass pass) {
    if (!g_world || !campaign::site(Site::Panel).valid()) return;
    const bool transparent = pass == gfx::Pass::Transparent;
    if (transparent) gfx::begin_glow();
    else rlSetTexture(rlGetTextureIdDefault());
    for (const Solid& solid : kSolids) {
        if (!standing(solid.site)) continue;
        const float away = std::hypot(campaign::site(solid.site).x - g_player.pos.x, campaign::site(solid.site).z - g_player.pos.y);
        if (away > std::min(190.0f, g_frame_terrain_horizon)) continue;
        const float yaw = facing_base(solid.site) + (solid.site == Site::Panel || solid.site == Site::Supplies ? kPi : 0.0f);
        const Placed o(solid.site, yaw);
        if (!o.visible(solid.site == Site::Aurora ? 12.0f : 6.0f)) continue;
        const bool used = campaign::site_used(solid.site);
        const int mission = campaign::story() ? campaign::progress().mission : 99;
        switch (solid.site) {
            case Site::Lander:      draw_lander(o, transparent); break;
            case Site::Cargo:       draw_cargo(o, mission > 1 || (mission == 1 && used), transparent); break;
            case Site::Panel:       draw_panel(o, transparent); break;
            case Site::Supplies:    draw_crate(o, !campaign::crate_ready(), transparent); break;
            case Site::Weapon:      draw_crate(o, mission > 0 || used, transparent); break;
            case Site::Aurora:
                draw_black_box(o, campaign::has(campaign::kBlackBox), transparent);
                if (!transparent) draw_hull_section(o);
                break;
            case Site::AuroraCrate: draw_crate(o, campaign::has(campaign::kHasPostParts), transparent); break;
            default:                draw_post(o, campaign::post_lit((int)solid.site - (int)Site::Post1), transparent); break;
        }
    }
    if (transparent) gfx::end_glow();
}

namespace campaign {

namespace {
void push_out(const Solid& solid) {
    const SitePos at = site(solid.site);
    const float yaw = facing_base(solid.site), s = std::sin(yaw), c = std::cos(yaw);
    const float x = at.x + solid.right * c + solid.front * s, z = at.z - solid.right * s + solid.front * c;
    const float dx = g_player.pos.x - x, dz = g_player.pos.y - z, d = std::hypot(dx, dz), reach = solid.radius + 0.3f;
    if (d >= reach || d < 0.01f || g_player.pos_y > terrain_surface_y(*g_world, x, z) + 3.0f) return;
    g_player.pos.x = x + dx / d * reach;
    g_player.pos.y = z + dz / d * reach;
}
}  // namespace

void keep_out_of_props() {
    if (!site(Site::Panel).valid()) return;
    for (const Solid& solid : kSolids)
        if (standing(solid.site)) push_out(solid);
    for (const Solid& solid : kHullSection) push_out(solid);
}

}  // namespace campaign
