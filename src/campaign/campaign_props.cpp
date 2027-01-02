#include "campaign/campaign_props.h"

#include "campaign/campaign_act3.h"
#include "campaign/campaign_act4.h"
#include "campaign/campaign_state.h"
#include "camera.h"
#include "game_clock.h"
#include "game_state.h"
#include "math_core.h"
#include "player_physics.h"
#include "prop_models.h"
#include "raymath.h"
#include "render_primitives.h"
#include "rlgl.h"
#include "terrain_surface.h"
#include "world.h"

#include <cmath>

extern int g_base_x, g_base_y;

namespace {

using campaign::Site;
using campaign::facing_base;

struct Rgb { float r, g, b; };
constexpr Rgb kAmber{1.0f, 0.62f, 0.20f}, kRed{1.0f, 0.20f, 0.14f}, kCool{0.62f, 0.90f, 1.0f}, kWarm{1.0f, 0.90f, 0.70f},
              kGreen{0.45f, 1.0f, 0.55f}, kLume{0.40f, 1.0f, 0.82f}, kSap{0.60f, 1.0f, 0.68f}, kEmber{1.0f, 0.44f, 0.15f};

// Um objeto assentado no chao: os pontos sao dados em metros a partir do pe' dele.
// `right` aponta para a direita da frente; a frente e' (sin yaw, cos yaw), como o resto do jogo.
class Placed {
public:
    // `right` e `front` afastam o objeto do lugar, no mesmo referencial; ele pousa no chao de onde ficar.
    Placed(gfx::Pass pass, Site site, float yaw, float right = 0.0f, float front = 0.0f, float turn = 0.0f)
        : m_pass(pass) {
        const campaign::SitePos at = campaign::site(site);
        const float x = (float)at.x + right * std::cos(yaw) + front * std::sin(yaw), z = (float)at.z - right * std::sin(yaw) + front * std::cos(yaw);
        const float y = at.valid() && g_world->in_bounds(world_to_tile(x), world_to_tile(z)) ? terrain_surface_y(*g_world, x, z) : 0.0f;
        m_sin = std::sin(yaw + turn);
        m_cos = std::cos(yaw + turn);
        m_yaw = yaw + turn;
        m_place = prop_place({x, y, z}, yaw + turn);
        m_place.look.dust = 0.45f;
    }
    // Solto no ar, `up` metros acima do pe' (a Semente).
    void floating(const char* name, float glow, float up, float spin) const {
        const Vector3 p = m_place.at.position;
        PropPlace place = prop_place({p.x, p.y + up, p.z}, m_yaw + spin);
        place.look.glow = glow;
        prop_draw(m_pass, name, place);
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
    void clean(float dust) { m_place.look.dust = dust; }
    bool visible(float radius) const {
        const Vector3 p = m_place.at.position;
        return gfx::visible({p.x, p.y + 1.0f, p.z}, radius);
    }

private:
    gfx::Pass m_pass;
    PropPlace m_place;
    float m_sin = 0.0f, m_cos = 1.0f, m_yaw = 0.0f;
};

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

// ---- Ato II ----

constexpr int kFissureMission = 6, kRuinsMission = 7;

bool playing(int mission) { return campaign::story() && campaign::progress().mission == mission; }

// O prato gira ate' achar a base enquanto o jogador segura a tecla.
void draw_antenna(const Placed& o) {
    const bool aligned = campaign::has(campaign::kAntennaAligned);
    const float hold = aligned ? 1.0f : campaign::g_run.hold_site == Site::Peak ? smoothstep01(0.0f, 1.0f, campaign::g_run.hold) : 0.0f;
    o.model("relay_antenna", 1.8f, {{"dish", {Lerp(-14.0f, 4.0f, hold), Lerp(142.0f, 0.0f, hold), 0.0f}},
                                    {"light_red", {}, shown(!aligned)}, {"light_green", {}, shown(aligned)}});
    o.halo(0.20f, 1.60f, 0.62f, 0.45f, aligned ? kGreen : kRed, 0.45f * (aligned ? 1.0f : alarm_pulse()));
}

// Com Helena dentro, as janelas acesas; depois dela, so' a luz da porta.
void draw_vesper(const Placed& o) {
    const bool empty = campaign::has(campaign::kHelenaHome);
    o.model("vesper_post", empty ? 0.35f : 2.0f);
    o.halo(0.0f, 2.94f, -1.88f, 0.9f, kWarm, empty ? 0.20f : 0.50f);
    o.halo(0.30f, 6.40f, -4.90f, 0.7f, kRed, 0.55f * alarm_pulse());
}

void draw_bench(const Placed& o) {
    const bool taken = campaign::has(campaign::kLabData);
    o.model("vesper_bench", taken ? 0.4f : 1.8f, {{"screen", {}, shown(!taken)}, {"core", {}, shown(!taken)}});
    if (!taken) o.halo(0.42f, 1.06f, 0.22f, 0.45f, kAmber, 0.45f);
}

// A fenda fica dois passos atras do ponto da carga, para se chegar a ele pela frente.
constexpr float kFissureBack = -2.6f;
void draw_fissure(Placed o) {
    o.clean(0.06f);                         // basalto recem-aberto, no meio do chao escuro
    const bool blown = campaign::has(campaign::kChargesBlown) && campaign::g_progress.burst > 1.2f;
    o.model("fissure", blown ? 2.6f : 0.9f, {{"cap", {}, shown(!blown)}, {"burst", {}, shown(blown)}});
    if (blown) o.halo(0.0f, 0.4f, 0.0f, 2.6f, kEmber, 0.30f);
}
void draw_charge(const Placed& o) {
    const float blink = animation_cycle(1.0, 1.0) < 0.25f ? 1.0f : 0.15f;
    o.model("blast_charge", 3.0f * blink);
    o.halo(0.0f, 1.21f, 0.0f, 0.55f, kRed, 0.65f * blink);
}

constexpr float kDetonatorRight = 1.7f;
void draw_detonator(const Placed& o) {
    const bool fired = campaign::has(campaign::kChargesBlown);
    const float pull = fired ? 1.0f : campaign::g_run.hold_site == Site::Panel ? campaign::g_run.hold : 0.0f;
    o.model("detonator", 1.8f, {{"lever", {78.0f * pull, 0.0f, 0.0f}}, {"light_amber", {}, shown(!fired)}, {"light_green", {}, shown(fired)}});
    o.halo(0.30f, 1.16f, -0.12f, 0.32f, fired ? kGreen : kAmber, 0.45f);
}

void draw_obelisk(const Placed& o, int index) {
    const Site site = (Site)((int)Site::Obelisk1 + index);
    const bool lit = campaign::has(campaign::kRuinsOpen) || (playing(kRuinsMission) && campaign::site_used(site));
    const float hold = campaign::g_run.hold_site == site ? campaign::g_run.hold : 0.0f, level = lit ? 2.8f : 1.1f + 1.4f * hold;
    const int symbol = campaign::obelisk_symbol(index);
    o.model("ruin_obelisk", level, {{"sym0", {}, shown(symbol == 0)}, {"sym1", {}, shown(symbol == 1)}, {"sym2", {}, shown(symbol == 2)},
                                    {"seams", {}, shown(lit)}});
    o.halo(0.0f, 2.02f, 0.46f, lit ? 1.5f : 0.8f, kLume, lit ? 0.40f : 0.18f + 0.2f * hold);
}

// Atras do altar, de frente para quem entra: a ordem, da esquerda para a direita.
constexpr float kMuralFront = -7.5f, kArchFront = 14.0f;
void draw_mural(const Placed& o) {
    const auto is = [](int place, int symbol) { return shown(campaign::mural_symbol(place) == symbol); };
    o.model("ruin_mural", 1.7f, {{"s0_0", {}, is(0, 0)}, {"s0_1", {}, is(0, 1)}, {"s0_2", {}, is(0, 2)}, {"s1_0", {}, is(1, 0)}, {"s1_1", {}, is(1, 1)},
                                 {"s1_2", {}, is(1, 2)}, {"s2_0", {}, is(2, 0)}, {"s2_1", {}, is(2, 1)}, {"s2_2", {}, is(2, 2)}});
    for (int i = -1; i <= 1; ++i) o.halo(1.62f * (float)i, 1.34f, 0.20f, 0.95f, kLume, 0.16f);
}

void draw_altar(const Placed& o) {
    const float open = 52.0f * smoothstep01(0.0f, 1.0f, campaign::g_run.altar);
    const bool taken = campaign::has(campaign::kHasSeed);
    o.model("ruin_altar", taken ? 0.7f : 2.0f, {{"claw0", {open, 0.0f, 0.0f}}, {"claw1", {0.0f, 0.0f, -open}}, {"claw2", {-open, 0.0f, 0.0f}}, {"claw3", {0.0f, 0.0f, open}}});
    if (taken) return;
    const float bob = 0.04f * std::sin(animation_cycle(1.1));
    o.floating("seed", 1.7f, 1.50f + bob, animation_cycle(0.5));
    o.halo(0.0f, 1.50f + bob, 0.0f, 1.2f, kSap, 0.42f);
}

struct Stone { const char* model; float right, front, turn, radius; };
constexpr Stone kRuinStones[] = {
    {"ruin_pillar", 7.2f, 9.0f, 0.4f, 0.85f}, {"ruin_pillar_broken", -7.4f, 9.6f, 2.6f, 0.85f}, {"ruin_pillar", -9.0f, 2.2f, 1.1f, 0.85f},
    {"ruin_pillar_broken", 9.2f, 2.0f, -0.3f, 0.85f}, {"ruin_pillar", 7.6f, -8.6f, 0.9f, 0.85f}, {"ruin_pillar", -7.6f, -8.2f, 0.2f, 0.85f},
    {"ruin_slab", 0.3f, 11.4f, 0.2f, 0.0f}, {"ruin_slab", -0.4f, 9.1f, 0.5f, 0.0f}, {"ruin_slab", 0.5f, 6.8f, 0.1f, 0.0f}, {"ruin_slab", -0.2f, 4.4f, 0.7f, 0.0f},
    {"ruin_slab", 2.5f, 1.4f, 0.4f, 0.0f}, {"ruin_slab", -2.5f, 0.8f, 0.0f, 0.0f}, {"ruin_slab", 1.6f, -4.9f, 0.3f, 0.0f}, {"ruin_slab", -1.4f, -4.7f, 0.9f, 0.0f}};

// Pilar que cairia em cima de um obelisco nao entra: os obeliscos procuram chao bom, entao mudam de lugar.
bool stone_fits(const Stone& stone) {
    const campaign::SitePos at = campaign::site(Site::Ruins);
    const float yaw = facing_base(Site::Ruins), x = at.x + stone.right * std::cos(yaw) + stone.front * std::sin(yaw), z = at.z - stone.right * std::sin(yaw) + stone.front * std::cos(yaw);
    for (int i = 0; i < 3; ++i) {
        const campaign::SitePos o = campaign::site((Site)((int)Site::Obelisk1 + i));
        if (std::hypot(o.x - x, o.z - z) < 4.0f) return false;
    }
    return true;
}

void draw_ruins(gfx::Pass pass, float yaw) {
    const Placed altar(pass, Site::Ruins, yaw);
    if (altar.visible(4.0f)) draw_altar(altar);
    const Placed mural(pass, Site::Ruins, yaw, 0.0f, kMuralFront);
    if (mural.visible(5.0f)) draw_mural(mural);
    const Placed arch(pass, Site::Ruins, yaw, 0.0f, kArchFront);
    if (arch.visible(8.0f)) {
        arch.model("ruin_arch", 1.6f);
        arch.halo(0.0f, 5.10f, 0.62f, 0.8f, kLume, 0.35f);
    }
    if (pass == gfx::Pass::Transparent) return;
    for (const Stone& stone : kRuinStones) {
        if (!stone_fits(stone)) continue;
        const Placed o(pass, Site::Ruins, yaw, stone.right, stone.front, stone.turn);
        if (o.visible(6.0f)) o.model(stone.model, 1.0f);
    }
}

// ---- O que existe, ate' onde se ve' e o que barra ----

struct Prop { Site site; float reach, size; };
constexpr Prop kProps[] = {
    {Site::Lander, 190, 6}, {Site::Cargo, 190, 6}, {Site::Panel, 190, 6}, {Site::Supplies, 190, 6}, {Site::Weapon, 190, 6}, {Site::Aurora, 190, 12},
    {Site::AuroraCrate, 190, 6}, {Site::Post1, 190, 6}, {Site::Post2, 190, 6}, {Site::Post3, 190, 6},
    {Site::Peak, 420, 7}, {Site::Vesper, 380, 13}, {Site::VesperLab, 120, 3}, {Site::Fissure1, 260, 9}, {Site::Fissure2, 260, 9}, {Site::Fissure3, 260, 9},
    {Site::Ruins, 300, 30}, {Site::Obelisk1, 300, 6}, {Site::Obelisk2, 300, 6}, {Site::Obelisk3, 300, 6}};

// Discos a partir do pe' do lugar, com a frente para a base. O casco da Aurora fica atras da caixa-preta.
struct Solid { Site site; float radius; float right = 0.0f, front = 0.0f; };
constexpr Solid kSolids[] = {
    {Site::Lander, 1.95f}, {Site::Cargo, 1.15f}, {Site::Panel, 0.55f}, {Site::Supplies, 0.75f}, {Site::Weapon, 0.75f},
    {Site::Aurora, 0.75f}, {Site::Aurora, 2.3f, -3.6f, -4.6f}, {Site::Aurora, 2.3f, -1.2f, -4.6f}, {Site::Aurora, 2.3f, 1.2f, -4.6f}, {Site::Aurora, 2.3f, 3.6f, -4.6f},
    {Site::AuroraCrate, 0.75f}, {Site::Post1, 0.45f}, {Site::Post2, 0.45f}, {Site::Post3, 0.45f},
    {Site::Peak, 1.15f},
    {Site::Vesper, 2.2f, -3.6f, -4.5f}, {Site::Vesper, 2.2f, -1.2f, -4.5f}, {Site::Vesper, 2.2f, 1.2f, -4.5f}, {Site::Vesper, 2.2f, 3.6f, -4.5f},
    {Site::Vesper, 1.25f, 0.0f, -2.7f}, {Site::Vesper, 1.95f, -6.7f, -4.5f}, {Site::Vesper, 1.35f, 5.95f, -4.7f}, {Site::Vesper, 0.75f, 3.0f, -1.6f},
    {Site::Vesper, 0.50f, -2.65f, -1.55f}, {Site::VesperLab, 0.70f},
    {Site::Fissure1, 0.9f, -1.8f, kFissureBack}, {Site::Fissure1, 0.9f, 0.0f, kFissureBack}, {Site::Fissure1, 0.9f, 1.8f, kFissureBack},
    {Site::Fissure2, 0.9f, -1.8f, kFissureBack}, {Site::Fissure2, 0.9f, 0.0f, kFissureBack}, {Site::Fissure2, 0.9f, 1.8f, kFissureBack},
    {Site::Fissure3, 0.9f, -1.8f, kFissureBack}, {Site::Fissure3, 0.9f, 0.0f, kFissureBack}, {Site::Fissure3, 0.9f, 1.8f, kFissureBack},
    {Site::Ruins, 1.05f}, {Site::Ruins, 0.9f, -1.7f, kMuralFront}, {Site::Ruins, 0.9f, 0.0f, kMuralFront}, {Site::Ruins, 0.9f, 1.7f, kMuralFront},
    {Site::Ruins, 0.95f, -2.3f, kArchFront}, {Site::Ruins, 0.95f, 2.3f, kArchFront},
    {Site::Obelisk1, 0.95f}, {Site::Obelisk2, 0.95f}, {Site::Obelisk3, 0.95f}};

// Em mundo antigo o modulo, a caixa da pistola e a de suprimentos nunca cairam.
bool standing(Site site) {
    if (!campaign::site(site).valid()) return false;
    switch (site) {
        case Site::Lander: case Site::Weapon: return campaign::has(campaign::kCrashSite);
        case Site::Supplies: return campaign::has(campaign::kCrashSite) || campaign::crate_ready();
        // Lugar gravado por versao antiga, com o chao ainda por aplainar: a historia ja' tinha acabado ali.
        case Site::Vesper: case Site::VesperLab: case Site::Ruins: case Site::Obelisk1: case Site::Obelisk2: case Site::Obelisk3:
            return campaign::has(campaign::kGroundReady);
        default: return true;
    }
}

}  // namespace

void campaign_props_draw(gfx::Pass pass) {
    if (!g_world || !campaign::site(Site::Panel).valid()) return;
    const bool transparent = pass == gfx::Pass::Transparent;
    if (transparent) gfx::begin_glow();
    for (const Prop& solid : kProps) {
        if (!standing(solid.site)) continue;
        const float away = std::hypot(campaign::site(solid.site).x - g_player.pos.x, campaign::site(solid.site).z - g_player.pos.y);
        if (away > std::min(solid.reach, g_frame_terrain_horizon)) continue;
        const float yaw = facing_base(solid.site) + (solid.site == Site::Panel || solid.site == Site::Supplies ? kPi : 0.0f);
        const Placed o(pass, solid.site, yaw);
        if (!o.visible(solid.size)) continue;
        const bool used = campaign::site_used(solid.site);
        const int mission = campaign::story() ? campaign::progress().mission : 99;
        switch (solid.site) {
            case Site::Lander:      draw_lander(o); break;
            case Site::Cargo:       draw_cargo(o, mission > 1 || (mission == 1 && used)); break;
            case Site::Panel:
                draw_panel(o);
                if (mission == kFissureMission) draw_detonator(Placed(pass, Site::Panel, yaw, kDetonatorRight, 0.0f));
                break;
            case Site::Supplies:    draw_crate(o, !campaign::crate_ready()); break;
            case Site::Weapon:      draw_crate(o, mission > 0 || used); break;
            case Site::Aurora:
                draw_black_box(o, campaign::has(campaign::kBlackBox));
                o.model("aurora_hull", 1.0f);
                break;
            case Site::AuroraCrate: draw_crate(o, campaign::has(campaign::kHasPostParts)); break;
            case Site::Peak:        draw_antenna(o); break;
            case Site::Vesper:      draw_vesper(o); break;
            case Site::VesperLab:   draw_bench(o); break;
            case Site::Fissure1: case Site::Fissure2: case Site::Fissure3:
                draw_fissure(Placed(pass, solid.site, yaw, 0.0f, kFissureBack));
                if (mission == kFissureMission && used && !campaign::has(campaign::kChargesBlown)) draw_charge(o);
                break;
            case Site::Ruins:       draw_ruins(pass, yaw); break;
            case Site::Obelisk1: case Site::Obelisk2: case Site::Obelisk3: draw_obelisk(o, (int)solid.site - (int)Site::Obelisk1); break;
            default:                draw_post(o, campaign::post_lit((int)solid.site - (int)Site::Post1)); break;
        }
    }
    if (transparent) gfx::end_glow();
    campaign::draw_world_events(pass);
}

namespace campaign {

namespace {
void push_out(const Obstacle& o) {
    const float dx = g_player.pos.x - o.x, dz = g_player.pos.y - o.z, d = std::hypot(dx, dz), reach = o.radius + 0.3f;
    if (d >= reach || d < 0.01f || g_player.pos_y > terrain_surface_y(*g_world, o.x, o.z) + o.height) return;
    g_player.pos.x = o.x + dx / d * reach;
    g_player.pos.y = o.z + dz / d * reach;
}
}  // namespace

float facing_base(Site s) {
    const SitePos at = site(s);
    return std::atan2((float)g_base_x - at.x, (float)g_base_y - at.z);
}

Vec2 beside(Site s, float right, float front) {
    const SitePos at = site(s);
    const float yaw = facing_base(s), sn = std::sin(yaw), cs = std::cos(yaw);
    return {at.x + right * cs + front * sn, at.z - right * sn + front * cs};
}

std::vector<Obstacle> obstacles() {
    std::vector<Obstacle> out;
    if (!site(Site::Panel).valid()) return out;
    const auto add = [&](Site where, float right, float front, float radius) {
        const Vec2 at = beside(where, right, front);
        out.push_back({at.x, at.y, radius});
    };
    for (const Solid& solid : kSolids)
        if (standing(solid.site)) add(solid.site, solid.right, solid.front, solid.radius);
    if (standing(Site::Ruins))
        for (const Stone& stone : kRuinStones)
            if (stone.radius > 0.0f && stone_fits(stone)) add(Site::Ruins, stone.right, stone.front, stone.radius);
    act_three_obstacles(out);
    act_four_obstacles(out);
    if (playing(kFissureMission)) {
        add(Site::Panel, -kDetonatorRight, 0.0f, 0.45f);     // o painel olha para fora da base
        for (int i = 0; i < 3; ++i) {
            const Site fissure = (Site)((int)Site::Fissure1 + i);
            if (site_used(fissure) && !has(kChargesBlown)) add(fissure, 0.0f, 0.0f, 0.35f);
        }
    }
    return out;
}

void keep_out_of_props() {
    if (g_run.in_vehicle) return;       // o corpo dele e' a lataria, e dela cuida a fisica
    for (const Obstacle& o : obstacles()) push_out(o);
}

}  // namespace campaign
