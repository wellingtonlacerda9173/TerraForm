// Desenho do Ato IV. Como no Ato III, nada guarda particula: tudo sai dos tempos gravados em Progress.

#include "camera.h"
#include "campaign/campaign_act3.h"
#include "campaign/campaign_act4.h"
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

#include <algorithm>
#include <cmath>

extern float g_day_time;

namespace campaign {
namespace {

struct Rgb { float r, g, b; };
constexpr Rgb kLamp{0.45f, 1.0f, 0.72f}, kSap{0.60f, 1.0f, 0.68f}, kLume{0.40f, 1.0f, 0.82f}, kAmber{1.0f, 0.62f, 0.20f}, kFlame{1.0f, 0.78f, 0.48f}, kWindow{1.0f, 0.84f, 0.58f};

Vector3 eye() { return {g_camera.position.x, g_camera.position.y, g_camera.position.z}; }
float ground(float x, float z) { return terrain_surface_y(*g_world, x, z); }
float from_eye(float x, float z) { return std::hypot(x - g_camera.position.x, z - g_camera.position.z); }
float night() { return compute_night_alpha(std::fmod(g_day_time, kDayLength) / kDayLength); }
Vector3 shown(bool on) { return on ? Vector3{} : kPropHidden; }
Vector3 point(const PropPlace& place, float right, float up, float front) { return anim::transform(place.at, {right, up, front}); }

void halo(Vector3 at, float radius, Rgb c, float alpha, int layers = 1) {
    for (int i = 0; i < layers; ++i) render_glow_disc_3d({at.x, at.y, at.z}, radius, c.r, c.g, c.b, alpha, 14);
}
// A nevoa apaga quase todo o brilho distante: em camadas ele ainda chega.
int layers_for(float away) { return std::clamp(1 + (int)(away / 240.0f), 1, 5); }

// ============================================================================ bancada da base

void draw_stand(gfx::Pass pass) {
    const SitePos at = site(Site::CoreStand);
    if (!has(kThermalSuit) || !at.valid() || from_eye(at.x, at.z) > 190.0f) return;
    PropPlace bench = prop_place({(float)at.x, ground(at.x, at.z), (float)at.z}, facing_base(Site::CoreStand) + kPi);
    if (!gfx::visible(point(bench, 0.0f, 0.9f, 0.0f), 2.0f)) return;
    const bool here = !has(kBeaconsTaken);
    bench.look.glow = here ? 1.6f : 0.4f;
    bench.look.dust = 0.25f;
    prop_draw(pass, "core_stand", bench, {{"pack0", {}, shown(here)}, {"pack1", {}, shown(here)}, {"pack2", {}, shown(here)}});
    if (!here) return;
    PropPlace core = prop_place(point(bench, -0.72f, 1.35f + 0.03f * std::sin(animation_cycle(1.4)), 0.0f), animation_cycle(0.6));
    core.look.glow = 1.8f;
    prop_draw(pass, "thermal_core", core, {{"rings", {animation_cycle(40.0, 360.0), 0.0f, animation_cycle(70.0, 360.0)}}});
    if (pass != gfx::Pass::Transparent) return;
    gfx::begin_glow();
    halo(core.at.position, 1.1f, kAmber, 0.42f);
    gfx::end_glow();
}

// ============================================================================ farois

struct BeaconPose { float legs, mast, lamp; };
BeaconPose beacon_pose(int index) {
    const float t = g_progress.beacon[(size_t)index];
    BeaconPose pose{smoothstep01(0.0f, 1.2f, t), smoothstep01(0.6f, kBeaconOpenSeconds - 0.2f, t), smoothstep01(kBeaconOpenSeconds - 0.2f, kBeaconOpenSeconds + 0.5f, t)};
    // Ferido na defesa, ele pisca.
    if (defending_beacon() && beacon_site(index) == last_beacon() && g_run.object_life < 0.6f) pose.lamp *= animation_cycle(5.0, 1.0) < 0.35f ? 0.35f : 1.0f;
    return pose;
}

Vector3 lamp_at(int index, float mast) {
    const SitePos at = site(beacon_site(index));
    return {(float)at.x, ground(at.x, at.z) + 0.19f + 7.62f - 4.65f * (1.0f - mast), (float)at.z};
}

Vector3 gate_eye() {
    const Vec2 foot = beside(Site::Seeder, 0.0f, kGateFront - 2.0f);
    const SitePos at = site(Site::Seeder);
    return {foot.x, ground(at.x, at.z) + 13.9f, foot.y};
}

void draw_beacon_body(gfx::Pass pass, int index, const BeaconPose& pose) {
    const Site where = beacon_site(index);
    const SitePos at = site(where);
    const float lit = g_progress.beacon[(size_t)index], placing = g_run.hold_site == where ? g_run.hold : 0.0f, y = ground(at.x, at.z);
    if (!gfx::visible({(float)at.x, y + 4.0f, (float)at.z}, 6.0f)) return;
    PropPlace stone = prop_place({(float)at.x, y, (float)at.z}, facing_base(where));
    stone.look.dust = 0.45f;
    stone.look.glow = lit > 0.0f ? 0.5f + 1.5f * pose.lamp : 0.35f;
    prop_draw(pass, "beacon_base", stone, {{"sym0", {}, shown(index == 0)}, {"sym1", {}, shown(index == 1)}, {"sym2", {}, shown(index == 2)}, {"seams", {}, shown(lit > 0.0f)}});
    if (lit <= 0.0f && placing <= 0.02f) return;
    PropPlace mast = prop_place({(float)at.x, y + 0.19f, (float)at.z}, facing_base(where));
    mast.built = lit > 0.0f ? 1.0f : placing;
    mast.look.dust = 0.10f;
    mast.look.glow = 0.5f + 2.3f * pose.lamp;
    const Vector3 down{0.0f, -1.55f * (1.0f - pose.mast), 0.0f}, tucked{0.0f, 0.95f * (1.0f - pose.legs), 0.0f};
    prop_draw(pass, "terraform_beacon", mast, {{"mast1", {}, down}, {"mast2", {}, down}, {"mast3", {}, down}, {"leg0", {}, tucked}, {"leg1", {}, tucked}, {"leg2", {}, tucked},
                                               {"ring", {0.0f, lit > 0.0f ? animation_cycle(48.0, 360.0) : 0.0f, 0.0f}}});
}

// De longe a lampada e' um ponto verde firme com uma coluna fina; os tres acesos apontam para a Sementeira.
void draw_beacon_light(int index, const BeaconPose& pose) {
    if (pose.lamp <= 0.0f) return;
    const Vector3 lamp = lamp_at(index, pose.mast);
    const float away = from_eye(lamp.x, lamp.z), dark = night(), flash = std::exp(-1.5f * std::max(0.0f, g_progress.beacon[(size_t)index] - kBeaconOpenSeconds));
    const int layers = layers_for(away);
    halo(lamp, 1.5f + 0.010f * away + 7.0f * flash, kLamp, (0.45f + 0.45f * dark) * pose.lamp, layers);
    halo(lamp, 5.0f + 0.020f * away, kLamp, (0.10f + 0.22f * dark) * pose.lamp, layers);
    render_light_column_3d({lamp.x, lamp.y, lamp.z}, 130.0f * pose.lamp, 0.25f + 0.0016f * away, 0.0f, kLamp.r, kLamp.g, kLamp.b, (0.16f + 0.34f * dark) * pose.lamp);
    if (beacons_lit() < kBeacons || g_progress.beacon[(size_t)index] < kBeaconOpenSeconds) return;
    const Vector3 gate = gate_eye();
    render_beam_3d({lamp.x, lamp.y, lamp.z}, {gate.x, gate.y, gate.z}, 0.35f + 0.0012f * away, kLume.r, kLume.g, kLume.b, 0.10f + 0.20f * dark);
}

void draw_beacons(gfx::Pass pass) {
    for (int i = 0; i < kBeacons; ++i) {
        const SitePos at = site(beacon_site(i));
        if (from_eye(at.x, at.z) < std::min(420.0f, g_frame_terrain_horizon)) draw_beacon_body(pass, i, beacon_pose(i));
    }
    if (pass != gfx::Pass::Transparent || beacons_lit() == 0) return;
    gfx::begin_glow();
    for (int i = 0; i < kBeacons; ++i) draw_beacon_light(i, beacon_pose(i));
    gfx::end_glow();
}

// ============================================================================ Sementeira

// Levada na mao ate' o coracao enquanto o jogador segura; depois ela fica.
float seed_hold() {
    if (has(kPlantOn)) return 1.0f;
    return g_run.hold_site == Site::Seeder ? smoothstep01(0.0f, 1.0f, g_run.hold) : 0.0f;
}

void draw_seed(gfx::Pass pass, const PropPlace& gate, float power) {
    const float hold = seed_hold();
    if (hold <= 0.02f) return;
    PropPlace seed = prop_place(point(gate, 0.0f, Lerp(1.0f, 2.9f, hold), Lerp(-3.6f, -6.55f, hold)), animation_cycle(0.5));
    seed.scale = 1.0f + 0.25f * hold;
    seed.look.glow = 1.7f + 1.2f * power;
    prop_draw(pass, "seed", seed);
    if (pass != gfx::Pass::Transparent) return;
    gfx::begin_glow();
    halo(point(gate, 0.0f, Lerp(1.4f, 3.4f, hold), Lerp(-3.5f, -6.4f, hold)), 1.4f + 2.2f * power, kSap, 0.45f + 0.35f * power);
    gfx::end_glow();
}

void draw_gate(gfx::Pass pass) {
    const SitePos at = site(Site::Seeder);
    if (from_eye(at.x, at.z) > std::min(1000.0f, g_frame_terrain_horizon)) return;
    const Vec2 foot = beside(Site::Seeder, 0.0f, kGateFront);
    PropPlace gate = prop_place({foot.x, ground(at.x, at.z), foot.y}, facing_base(Site::Seeder));
    if (!gfx::visible(point(gate, 0.0f, 11.0f, -2.0f), 21.0f)) return;
    const bool awake = beacons_lit() == kBeacons, on = has(kPlantOn);
    const float power = on ? smoothstep01(0.0f, 4.0f, g_progress.plant) : 0.0f, pulse = 0.5f + 0.5f * std::sin(animation_cycle(1.2));
    const float open = 2.95f * smoothstep01(0.0f, 1.0f, g_run.door), turn = awake ? 1.0f : 0.0f, spin = on ? 36.0f : 9.0f;
    gate.look.dust = 0.45f * (1.0f - 0.7f * power);
    const float hold = seed_hold();                // com a Semente chegando perto, as nervuras ja' acendem
    gate.look.glow = 0.8f + (awake ? 0.5f * pulse : 0.0f) + 0.5f * hold + 1.1f * power;
    prop_draw(pass, "seeder_gate", gate, {{"door_l", {}, {open, 0.0f, 0.0f}}, {"door_r", {}, {-open, 0.0f, 0.0f}},
                                          {"sym0", {}, shown(beacon_lit(0))}, {"sym1", {}, shown(beacon_lit(1))}, {"sym2", {}, shown(beacon_lit(2))},
                                          {"ring0", {0.0f, 0.0f, turn * animation_cycle(spin, 360.0)}}, {"ring1", {0.0f, 0.0f, -turn * animation_cycle(1.5f * spin, 360.0)}},
                                          {"ring2", {0.0f, 0.0f, turn * animation_cycle(2.0f * spin, 360.0)}}, {"eye", {}, shown(awake)}, {"veins", {}, shown(hold > 0.3f)}, {"seams", {}, shown(awake)}});
    draw_seed(pass, gate, power);
    if (pass != gfx::Pass::Transparent || !awake) return;
    const Vector3 iris = gate_eye();
    const float away = from_eye(iris.x, iris.z);
    gfx::begin_glow();
    halo(iris, 3.2f + 0.006f * away + 2.5f * power, kSap, 0.30f + 0.12f * pulse + 0.35f * power, layers_for(away));
    gfx::end_glow();
}

// O Guardiao empurra do centro: a petala tomba para fora.
void draw_petals(gfx::Pass pass) {
    for (int i = 0; i < kPetals; ++i) {
        const Petal petal = arena_petal(i);
        const float y = ground(petal.x, petal.z);
        if (from_eye(petal.x, petal.z) > std::min(420.0f, g_frame_terrain_horizon) || !gfx::visible({petal.x, y + 2.0f, petal.z}, 5.5f)) continue;
        PropPlace place = prop_place({petal.x, y, petal.z}, petal.yaw);
        place.look.dust = 0.45f;
        place.look.glow = beacons_lit() == kBeacons ? 1.2f : 0.3f;
        if (g_progress.petals >> i & 1u) {
            const float fall = std::min(1.0f, g_run.petal_down[(size_t)i] / kPetalFallSeconds), angle = 82.0f * DEG2RAD * fall * fall;
            place.at.rotation = QuaternionMultiply(QuaternionFromAxisAngle({std::cos(petal.yaw), 0.0f, -std::sin(petal.yaw)}, angle), place.at.rotation);
            place.look.glow = 0.0f;
        }
        prop_draw(pass, "seeder_petal", place);
    }
}

// A usina acorda: uma coluna sobe do olho e um aro de luz corre pelo chao, levando o verde.
void draw_awakening() {
    const float t = g_progress.plant;
    if (!has(kPlantOn) || t >= kPlantSeconds) return;
    const Vector3 iris = gate_eye();
    const float away = from_eye(iris.x, iris.z), up = smoothstep01(1.5f, 6.0f, t), level = up * (1.0f - smoothstep01(0.65f * kPlantSeconds, kPlantSeconds, t));
    gfx::begin_glow();
    render_light_column_3d({iris.x, iris.y, iris.z}, 620.0f * up, 1.6f + 0.004f * away, 0.0f, kSap.r, kSap.g, kSap.b, 0.60f * level);
    render_light_column_3d({iris.x, iris.y, iris.z}, 620.0f * up, 0.5f + 0.002f * away, 0.0f, 0.92f, 1.0f, 0.94f, 0.75f * level);
    const float radius = 9.0f * (t - 2.5f), fade = smoothstep01(2.5f, 5.0f, t) * (1.0f - smoothstep01(0.5f * kPlantSeconds, 0.9f * kPlantSeconds, t));
    constexpr int kDots = 96;
    for (int i = 0; i < kDots && fade > 0.0f; ++i) {
        const float a = 2.0f * kPi * (float)i / (float)kDots, x = iris.x + radius * std::cos(a), z = iris.z + radius * std::sin(a);
        if (from_eye(x, z) < 500.0f) halo({x, ground(x, z) + 0.8f, z}, 1.6f + 0.030f * radius, kSap, 0.34f * fade);
    }
    gfx::end_glow();
}

// ============================================================================ capsulas

// Fita virada para a camera, cheia na capsula e sumindo para tras.
void trail(Vector3 from, Vector3 to, float width, Rgb c, float alpha) {
    const Vector3 side = Vector3Scale(Vector3Normalize(Vector3CrossProduct(Vector3Subtract(to, from), Vector3Subtract(eye(), to))), width);
    rlColor4f(c.r, c.g, c.b, 0.0f);
    rlVertex3f(from.x, from.y, from.z);
    rlVertex3f(from.x, from.y, from.z);
    rlColor4f(c.r, c.g, c.b, alpha);
    rlVertex3f(to.x + side.x, to.y + side.y, to.z + side.z);
    rlVertex3f(to.x - side.x, to.y - side.y, to.z - side.z);
}

// A chuva apaga qualquer brilho a meio quilometro. No ar, a capsula e' desenhada na mesma direcao e perto do olho;
// chegando ao chao volta ao lugar dela, para as arvores e os morros a taparem.
Vector3 through_the_rain(const Vec3& at, float above) {
    constexpr float kReach = 130.0f;
    const Vector3 real{at.x, at.y, at.z}, from = eye();
    const float away = Vector3Distance(real, from), closer = std::min(1.0f, kReach / std::max(away, 1.0f));
    return Vector3Lerp(from, real, Lerp(1.0f, closer, smoothstep01(15.0f, 90.0f, above)));
}

// De perto, a pousada e' o mesmo modulo em que o jogador caiu; de longe bastam as luzes de draw_pods().
void draw_landed(gfx::Pass pass) {
    constexpr float kReach = 220.0f;
    for (int i = 0; i < kPodGroups * kPodsPerGroup && g_progress.landing > 0.0f; ++i) {
        Pod pod{};
        if (!pod_at(i, pod) || pod.burn > 0.0f || from_eye(pod.at.x, pod.at.z) > kReach) continue;
        PropPlace place = prop_place({pod.at.x, pod.at.y - kPodRest, pod.at.z}, 2.0f * kPi * place_hash(i, 241));
        place.look.dust = 0.2f;
        place.look.glow = 1.3f;
        prop_draw(pass, "camp_lander", place, {{"light_red", {}, kPropHidden}});
    }
}

void draw_pods() {
    if (g_progress.landing <= 0.0f) return;
    std::vector<Pod> pods;
    pods.reserve(kPodGroups * kPodsPerGroup);
    for (int i = 0; i < kPodGroups * kPodsPerGroup; ++i) {
        Pod pod{};
        if (!pod_at(i, pod)) continue;
        const Vector3 at = through_the_rain(pod.at, 1000.0f), tail = through_the_rain(pod.from, 1000.0f);      // o corte distante nao vale para elas
        if (gfx::visible(at, 5.5f + Vector3Distance(at, tail))) pods.push_back(pod);
    }
    gfx::begin_glow();
    rlSetTexture(rlGetTextureIdDefault());
    rlBegin(RL_QUADS);
    for (const Pod& pod : pods) {
        if (pod.burn <= 0.0f) continue;
        const Vector3 at = through_the_rain(pod.at, pod.above), from = through_the_rain(pod.from, pod.above + pod.from.y - pod.at.y);
        trail(from, at, 0.0042f * Vector3Distance(at, eye()), kFlame, 0.75f * pod.burn);
    }
    rlEnd();
    const float dark = night();
    const bool raining = g_progress.landing < kLandingSeconds;        // na cena final, as pousadas tambem vencem a chuva
    for (const Pod& pod : pods) {
        const Vector3 at = through_the_rain(pod.at, raining && pod.burn <= 0.0f ? 1000.0f : pod.above);
        const float away = Vector3Distance(at, eye());
        // Pousada, fica a luz das janelas: 'a noite o vale parece uma cidade.
        if (pod.burn <= 0.0f) {
            halo({at.x, at.y + 1.5f, at.z}, 0.7f + 0.0040f * away, kWindow, 0.10f + 0.60f * dark, 1 + layers_for(away));
            continue;
        }
        halo(at, 0.026f * away, kFlame, 0.18f + 0.20f * pod.burn);
        halo(at, (0.0060f + 0.0035f * pod.burn) * away, {1.0f, 0.94f, 0.84f}, 1.0f, 2);
    }
    gfx::end_glow();
}

}  // namespace

void draw_act_four(gfx::Pass pass) {
    if (!g_world) return;
    draw_stand(pass);
    if (!has(kAct4Ready)) return;
    draw_beacons(pass);
    draw_gate(pass);
    draw_petals(pass);
    draw_landed(pass);
    if (pass != gfx::Pass::Transparent) return;
    draw_awakening();
    draw_pods();
}

}  // namespace campaign
