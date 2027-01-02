#include "creatures/internal.h"

#include "camera.h"
#include "gfx/model.h"
#include "lighting.h"
#include "raymath.h"
#include "render_primitives.h"
#include "session_state.h"

#include <string>

// Desenho das criaturas. Todo o movimento ja' vem pronto do Body; aqui so' se escolhe o nivel de detalhe e
// a aparencia de cada uma.
namespace creatures {

std::vector<Creature> g_statues;
SESSION_STATE(g_statues);

namespace {

gfx::Model s_models[kAllEnemyTypes];

constexpr float kGlow = 3.0f;                   // para as frestas aparecerem de dia
// Alem daqui vai a malha leve.
constexpr float kDetail[kAllEnemyTypes] = {16.0f, 30.0f, 34.0f, 40.0f, 90.0f};

float eye_distance(Vector3 at) { return Vector3Distance(at, v3(g_camera.position)); }

// Quanto do aviso ja' passou, 0 fora dele.
float warning(const Creature& c) {
    return c.attack.act != Act::None && c.attack.stage == Attack::Stage::Wind ? c.attack.time/std::max(c.attack.wind, 0.01f) : 0.0f;
}

void draw_body(gfx::Pass pass, const Creature& c, float sink, float dead_time) {
    const EnemyArchetype& a = enemy_archetype(c.type);
    const gfx::Model& model = s_models[(int)c.type];
    if (!c.body.ready() || !model.ready()) {
        // Sem modelo o bicho ainda precisa ser visto.
        if (gfx::visible({c.x, c.y + 0.5f*a.scale, c.z}, a.scale))
            render_box_oriented_3d({c.x, c.y + 0.5f*a.scale + c.hop, c.z}, 0.6f*a.scale, a.scale, 0.9f*a.scale, PI/2.0f - c.yaw, 0.20f, 0.15f, 0.14f, 1.0f);
        return;
    }
    const Rig& rig = *c.body.rig();
    Vector3 origin = c.body.origin();
    const float radius = 0.75f*std::max(rig.length, rig.height);
    origin.y -= sink;
    if (!gfx::visible({origin.x, origin.y + 0.5f*rig.height, origin.z}, radius)) return;
    const float away = eye_distance(origin);
    if (pass == gfx::Pass::Shadow && away > 70.0f + 6.0f*rig.height) return;

    gfx::ModelLook look;
    look.dust = 0.12f + 0.5f*std::min(dead_time/20.0f, 1.0f);
    look.scorch = 0.65f*(1.0f - std::clamp((float)c.hp/(float)c.max_hp, 0.0f, 1.0f));
    // O brilho sobe no aviso e no tiro certeiro, e se apaga na morte.
    look.glow = dead_time > 0.0f ? kGlow*std::max(0.0f, 1.0f - dead_time/2.2f) : kGlow + 5.0f*warning(c);
    if (c.flinch > 0.0f && c.flinch_weak) look.glow += 9.0f*std::min(c.flinch/0.22f, 1.0f);
    model.draw(pass, origin, c.body.bones(), look, away > kDetail[(int)c.type] ? std::min(1, model.levels() - 1) : 0);
}

// Escuro sob cada pata: assenta o bicho no chao mesmo onde a sombra do sol nao chega.
void draw_contact(const Creature& c) {
    if (!c.body.ready() || eye_distance({c.x, c.y, c.z}) > 40.0f) return;
    const anim::Gait& gait = c.body.gait();
    const float size = c.type == EnemyType::Crawler ? 0.07f : (c.type == EnemyType::Guardian ? 1.7f : 0.24f);
    if (c.hop > 0.0f) {
        ground_disc({c.x, c.y + 0.02f, c.z}, 0.34f, {0.0f, 0.0f, 0.0f}, 0.30f);
        return;
    }
    if (c.type == EnemyType::Guardian && boss_state().stage == BossStage::Entering) return;
    for (int i = 0; i < gait.spec().feet; ++i) {
        const anim::Foot& foot = gait.foot(i);
        if (foot.load > 0.05f) ground_disc({foot.position.x, foot.plant.y + 0.02f, foot.position.z}, size, {0.0f, 0.0f, 0.0f}, 0.42f*foot.load);
    }
    if (c.type == EnemyType::Crawler) ground_disc({c.x, c.y + 0.015f, c.z}, 0.30f, {0.0f, 0.0f, 0.0f}, 0.30f);
}

// Aviso do golpe: os olhos e, em quem atira, a boca acendem.
void draw_warning(const Creature& c) {
    const float t = warning(c);
    if (t <= 0.0f || !c.body.ready() || c.type == EnemyType::Guardian) return;
    const EnemyArchetype& a = enemy_archetype(c.type);
    const Vector3 color{a.eye_r, a.eye_g, a.eye_b};
    const float size = 0.05f + 0.05f*a.scale;
    for (const anim::Socket* eye : c.body.rig()->eyes) soft_disc(c.body.at(eye).position, size*(0.6f + 0.6f*t), color, 0.55f*t);
    if (c.attack.act == Act::Shoot) soft_disc(c.body.at(c.body.rig()->muzzle).position, (0.10f + 1.1f*a.projectile_radius)*(0.4f + 0.6f*t), color, 0.75f*t);
}

}  // namespace

const gfx::Model& model_of(EnemyType type) { return s_models[(int)type]; }

}  // namespace creatures

using namespace creatures;

void creatures_load() {
    for (int i = 0; i < kAllEnemyTypes; ++i) s_models[i].load((std::string("characters/") + model_name((EnemyType)i)).c_str());
}

void creatures_unload() {
    for (gfx::Model& model : s_models) model.unload();
}

void creatures_draw(gfx::Pass pass) {
    rlSetTexture(rlGetTextureIdDefault());
    if (pass != gfx::Pass::Transparent) {
        for (const Creature& c : g_creatures) draw_body(pass, c, 0.0f, 0.0f);
        for (const Corpse& corpse : g_corpses) draw_body(pass, corpse.creature, corpse.sink, std::max(corpse.time, 0.001f));
        for (const Creature& c : g_statues) draw_body(pass, c, 0.0f, c.hp > 0 ? 0.0f : 1.0f);
        boss_draw(pass);
        rlSetTexture(rlGetTextureIdDefault());
        draw_nests(pass);
        if (pass == gfx::Pass::Opaque) draw_projectiles(false);
        return;
    }
    for (const Creature& c : g_creatures) draw_contact(c);
    fx_draw(false);
    boss_draw(pass);
    gfx::begin_glow();
    for (const Creature& c : g_creatures) draw_warning(c);
    draw_projectiles(true);
    fx_draw(true);
    draw_shots(true);
    gfx::end_glow();
}

void creatures_collect_lights(std::vector<Light2D>& lights) {
    for (const CreatureProjectile& p : g_creature_projectiles) lights.push_back({p.x, p.z, p.y, 5.0f, 0.55f, p.r, p.g, p.b, false, 0.0f});
    combat_collect_lights(lights);
    boss_collect_lights(lights);
}
