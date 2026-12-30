#include "campaign/campaign_props.h"

#include "campaign/campaign_state.h"
#include "game_clock.h"
#include "game_state.h"
#include "math_core.h"
#include "player_physics.h"
#include "prop_models.h"
#include "render_primitives.h"
#include "rlgl.h"
#include "terrain_surface.h"
#include "world.h"

#include <cmath>

extern int g_base_x, g_base_y;

namespace {

using campaign::Site;

struct Rgb { float r, g, b; };
constexpr Rgb kAmber{1.0f, 0.62f, 0.20f}, kRed{1.0f, 0.20f, 0.14f}, kCool{0.62f, 0.90f, 1.0f}, kWarm{1.0f, 0.90f, 0.70f};

// Um objeto assentado no chao: os pontos sao dados em metros a partir do pe' dele.
// `right` aponta para a direita da frente; a frente e' (sin yaw, cos yaw), como o resto do jogo.
class Placed {
public:
    Placed(gfx::Pass pass, Site site, float yaw) : m_pass(pass), m_sin(std::sin(yaw)), m_cos(std::cos(yaw)) {
        const campaign::SitePos at = campaign::site(site);
        const float x = (float)at.x, z = (float)at.z;
        const float y = at.valid() && g_world->in_bounds(at.x, at.z) ? terrain_surface_y(*g_world, x, z) : 0.0f;
        m_place = prop_place({x, y, z}, yaw);
        m_place.look.dust = 0.45f;
    }
    void model(const char* name, float glow, std::initializer_list<PropPart> parts = {}) const {
        PropPlace place = m_place;
        place.look.glow = glow;
        prop_draw(m_pass, name, place, parts);
    }
    // So' no passe transparente.
    void halo(float right, float up, float front, float radius, Rgb c, float alpha) const {
        if (m_pass != gfx::Pass::Transparent) return;
        const Vector3 p = m_place.at.position;
        render_glow_disc_3d({p.x + right * m_cos + front * m_sin, p.y + up, p.z - right * m_sin + front * m_cos}, radius,
                            c.r, c.g, c.b, alpha, 14);
    }
    bool visible(float radius) const {
        const Vector3 p = m_place.at.position;
        return gfx::visible({p.x, p.y + 1.0f, p.z}, radius);
    }

private:
    gfx::Pass m_pass;
    PropPlace m_place;
    float m_sin, m_cos;
};

float facing_base(Site site) {
    const campaign::SitePos at = campaign::site(site);
    return std::atan2((float)g_base_x - at.x, (float)g_base_y - at.z);
}

float alarm_pulse() { return 0.35f + 0.65f * std::fabs(std::sin((float)game_time() * 3.4f)); }

// Luz que troca de cor: o modelo tem as duas pecas, e a que nao vale some.
constexpr Vector3 kShown{};
Vector3 shown(bool on) { return on ? kShown : kPropHidden; }

// Capsula conica de pouso, tombada de leve, com a escotilha aberta e o painel do alarme do lado de fora.
void draw_lander(const Placed& o) {
    const bool ringing = campaign::alarm() > 0.0f;
    const Rgb light = ringing ? kRed : kCool;
    const float level = ringing ? alarm_pulse() : 0.45f;
    o.model("camp_lander", 3.0f * level, {{"light_cool", {}, shown(!ringing)}, {"light_red", {}, shown(ringing)}});
    o.halo(0.0f, 3.05f, 0.0f, 0.9f, light, 0.55f * level);
    o.halo(1.25f, 1.25f, -1.56f, 0.5f, light, 0.45f * level);
}

// Caixa da Aurora: fechada, com a faixa acesa; aberta, com a tampa para tras e apagada.
void draw_crate(const Placed& o, bool opened) {
    o.model("camp_crate", opened ? 0.0f : 1.6f, {{"lid", {opened ? -104.0f : 0.0f, 0.0f, 0.0f}}});
    if (!opened) o.halo(0.0f, 0.55f, 0.40f, 0.75f, kAmber, 0.40f);
}

// Capsula de carga: cilindro deitado com paraquedas murcho atras.
void draw_cargo(const Placed& o, bool opened) {
    if (opened) o.model("camp_cargo", 0.0f, {{"door", {0.0f, 112.0f, 0.0f}}});
    else o.model("camp_cargo", 1.6f);
    if (!opened) o.halo(0.0f, 0.95f, 1.18f, 0.9f, kAmber, 0.40f);
}

// Console ao lado da eclusa: ambar quando a base esta' sem energia, frio quando voltou.
void draw_panel(const Placed& o) {
    const bool on = campaign::base_powered();
    const float level = on ? 0.6f : 0.45f + 0.35f * std::fabs(std::sin((float)game_time() * 1.8f));
    o.model("camp_panel", 2.0f * level, {{"screen_cool", {}, shown(on)}, {"screen_amber", {}, shown(!on)}});
    o.halo(0.0f, 1.22f, 0.24f, 0.65f, on ? kCool : kAmber, 0.40f * level);
}

void draw_post(const Placed& o, bool lit) {
    o.model("camp_post", lit ? 3.0f : 0.0f);
    if (lit) o.halo(0.0f, 4.26f, 0.42f, 1.7f, kWarm, 0.55f);
}

// A caixa-preta e' laranja, como as de verdade, presa a um suporte arrancado do casco.
void draw_black_box(const Placed& o, bool taken) {
    o.model("aurora_recorder", 2.4f * alarm_pulse(), {{"recorder", {}, shown(!taken)}});
    if (!taken) o.halo(0.0f, 0.92f, 0.32f, 0.7f, kRed, 0.45f * alarm_pulse());
}

// O casco da Aurora (aurora_hull) fica atras da caixa-preta, ao longo de `right`: estes discos barram o jogador.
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
    for (const Solid& solid : kSolids) {
        if (!standing(solid.site)) continue;
        const float away = std::hypot(campaign::site(solid.site).x - g_player.pos.x, campaign::site(solid.site).z - g_player.pos.y);
        if (away > std::min(190.0f, g_frame_terrain_horizon)) continue;
        const float yaw = facing_base(solid.site) + (solid.site == Site::Panel || solid.site == Site::Supplies ? kPi : 0.0f);
        const Placed o(pass, solid.site, yaw);
        if (!o.visible(solid.site == Site::Aurora ? 12.0f : 6.0f)) continue;
        const bool used = campaign::site_used(solid.site);
        const int mission = campaign::story() ? campaign::progress().mission : 99;
        switch (solid.site) {
            case Site::Lander:      draw_lander(o); break;
            case Site::Cargo:       draw_cargo(o, mission > 1 || (mission == 1 && used)); break;
            case Site::Panel:       draw_panel(o); break;
            case Site::Supplies:    draw_crate(o, !campaign::crate_ready()); break;
            case Site::Weapon:      draw_crate(o, mission > 0 || used); break;
            case Site::Aurora:
                draw_black_box(o, campaign::has(campaign::kBlackBox));
                o.model("aurora_hull", 1.0f);
                break;
            case Site::AuroraCrate: draw_crate(o, campaign::has(campaign::kHasPostParts)); break;
            default:                draw_post(o, campaign::post_lit((int)solid.site - (int)Site::Post1)); break;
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
