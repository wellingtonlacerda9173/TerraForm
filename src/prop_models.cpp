#include "prop_models.h"

#include "camera.h"
#include "gfx/instanced.h"
#include "raymath.h"
#include "render_primitives.h"
#include "session_state.h"
#include "user_paths.h"

#include <algorithm>
#include <cmath>
#include <cstring>
#include <memory>
#include <string>

std::vector<PropStatue> g_prop_statues;
SESSION_STATE(g_prop_statues);

const std::vector<PropInfo>& prop_list() {
    static const std::vector<PropInfo> list = {
        {"base_dome", {20.0f, 12.5f, 20.0f}, 13500},
        {"base_control", {10.0f, 9.0f, 10.0f}, 9500},
        {"base_lab", {10.0f, 7.5f, 10.0f}, 9500},
        {"base_airlock", {10.0f, 7.5f, 10.0f}, 9500},
        {"base_dorm", {10.0f, 7.5f, 10.0f}, 9500},
        {"base_greenhouse", {8.0f, 6.6f, 8.0f}, 9500},
        {"base_workshop", {8.0f, 6.6f, 8.0f}, 9500},
        {"base_corridor", {3.8f, 3.4f, 12.0f}, 2200},
        {"base_corridor_side", {3.2f, 3.0f, 13.0f}, 2200},
        {"base_tank", {4.8f, 5.3f, 4.8f}, 2000},
        {"base_mast_09", {0.9f, 9.0f, 0.9f}, 1700},
        {"base_mast_10", {0.9f, 10.0f, 0.9f}, 1700},
        {"base_mast_11", {0.9f, 11.0f, 0.9f}, 1700},
        {"base_mast_13", {0.9f, 13.0f, 0.9f}, 1700},
        {"base_hatch", {3.8f, 3.8f, 0.3f}, 3000},
        {"mod_solar", {1.3f, 1.2f, 1.3f}, 5000},
        {"mod_generator", {1.2f, 1.3f, 1.2f}, 6000},
        {"mod_water", {1.2f, 1.6f, 1.2f}, 6000},
        {"mod_oxygen", {1.2f, 1.4f, 1.2f}, 6000},
        {"mod_greenhouse", {1.3f, 1.3f, 1.3f}, 7000},
        {"mod_greenhouse_glass", {1.3f, 1.3f, 1.3f}, 1500},
        {"mod_workshop", {1.3f, 1.4f, 1.3f}, 6000},
        {"mod_co2", {1.3f, 1.8f, 1.3f}, 6000},
        {"mod_habitat", {1.3f, 1.5f, 1.3f}, 6000},
        {"mod_terraformer", {1.2f, 2.2f, 1.2f}, 7000},
        {"mod_scaffold", {1.3f, 1.6f, 1.3f}, 3500},
        {"aurora_hull", {12.0f, 3.4f, 6.0f}, 22000},
        {"aurora_recorder", {1.1f, 1.2f, 0.8f}, 2500},
        {"camp_lander", {4.6f, 3.0f, 4.6f}, 9000},
        {"camp_crate", {1.2f, 0.8f, 0.8f}, 2500},
        {"camp_cargo", {1.6f, 1.6f, 2.2f}, 6000},
        {"camp_panel", {0.9f, 1.5f, 0.6f}, 2500},
        {"camp_post", {0.8f, 4.5f, 0.8f}, 2500},
        {"relay_antenna", {4.2f, 5.9f, 3.7f}, 7000},
        {"vesper_post", {15.2f, 6.4f, 6.3f}, 16000},
        {"vesper_bench", {1.6f, 1.45f, 1.0f}, 2500},
        {"blast_charge", {1.0f, 1.35f, 1.0f}, 4000},
        {"thermal_probe", {3.0f, 3.4f, 2.7f}, 6000},
        {"creature_nest", {4.6f, 2.2f, 4.5f}, 10000},
        {"creature_nest_burnt", {4.6f, 1.2f, 4.1f}, 5500},
        {"thermal_core", {0.52f, 0.55f, 0.52f}, 5000},
        {"core_cradle", {3.1f, 1.9f, 3.4f}, 6000},
        {"ice_floe", {1.8f, 0.3f, 1.9f}, 400},
        {"detonator", {1.0f, 1.75f, 1.0f}, 2500},
        {"fissure", {8.0f, 0.6f, 8.0f}, 4500},
        {"ruin_obelisk", {2.0f, 4.8f, 1.8f}, 2500},
        {"ruin_mural", {5.8f, 3.2f, 1.2f}, 3500},
        {"ruin_altar", {2.1f, 1.9f, 2.1f}, 3000},
        {"ruin_pillar", {1.8f, 5.6f, 1.8f}, 1500},
        {"ruin_pillar_broken", {1.8f, 2.4f, 1.8f}, 1500},
        {"ruin_arch", {6.8f, 5.9f, 1.8f}, 3000},
        {"ruin_slab", {1.7f, 0.1f, 1.9f}, 200},
        {"seed", {0.42f, 0.82f, 0.42f}, 6500},
        {"terraform_beacon", {3.1f, 8.45f, 2.8f}, 9000},
        {"core_stand", {2.4f, 1.7f, 0.86f}, 7000},
        {"beacon_base", {4.7f, 2.7f, 4.9f}, 4200},
        {"seeder_petal", {3.8f, 4.6f, 3.2f}, 1500},
        {"seeder_gate", {30.5f, 24.3f, 14.3f}, 14000},
        {"pistol_mk1", {0.08f, 0.2f, 0.38f}, 6000},
        {"pistol_mk2", {0.08f, 0.2f, 0.38f}, 6000},
        {"pistol_mk3", {0.08f, 0.2f, 0.38f}, 6000},
        {"drill", {0.08f, 0.2f, 0.5f}, 6000},
        {"rover", {2.2f, 2.0f, 3.4f}, 27000},
    };
    return list;
}

namespace {

struct Entry {
    std::string name;
    gfx::InstancedModel model;
    Entry* glass = nullptr;
    Vector3 size{0.5f, 0.5f, 0.5f};
};
std::vector<std::unique_ptr<Entry>> s_entries;      // na placa: não é estado de sessão

Entry& entry(const char* name) {
    for (const auto& e : s_entries)
        if (e->name == name) return *e;
    s_entries.push_back(std::make_unique<Entry>());
    Entry& e = *s_entries.back();
    e.name = name;
    for (const PropInfo& info : prop_list())
        if (e.name == info.name) e.size = info.size;
    e.model.load(("props/" + e.name).c_str());
    for (const PropInfo& info : prop_list())
        if (e.name + "_glass" == info.name) e.glass = &entry(info.name);
    return e;
}

void draw_box(gfx::Pass pass, const Entry& e, const PropPlace& place) {
    if (pass == gfx::Pass::Transparent) return;
    const Vector3 middle = anim::transform(place.at, {0.0f, 0.5f*e.size.y*place.scale, 0.0f});
    if (!gfx::visible(middle, Vector3Length(e.size)*place.scale)) return;
    const Vector3 front = Vector3RotateByQuaternion({0.0f, 0.0f, 1.0f}, place.at.rotation);
    rlSetTexture(rlGetTextureIdDefault());
    render_chamfered_box_3d({middle.x, middle.y, middle.z}, e.size.x*place.scale, e.size.y*place.scale, e.size.z*place.scale,
                            std::atan2(front.x, front.z), 0.55f, 0.55f, 0.56f);
}

void pose_parts(const anim::Skeleton& skeleton, std::initializer_list<PropPart> parts, anim::Joint* out) {
    anim::Pose pose = skeleton.rest;
    for (const PropPart& part : parts) {
        const int bone = skeleton.bone(part.bone);
        if (bone < 0) continue;
        pose.local[bone].position = Vector3Add(pose.local[bone].position, part.shift);
        anim::rotate(pose, bone, part.degrees);
    }
    anim::to_model(skeleton, pose, out);
}

}  // namespace

PropPlace prop_place(Vector3 position, float yaw) {
    PropPlace place;
    place.at = {QuaternionFromAxisAngle({0.0f, 1.0f, 0.0f}, yaw), position};
    return place;
}

void props_load() {
    for (const PropInfo& info : prop_list()) entry(info.name);
}

void props_unload() {
    for (const auto& e : s_entries) e->model.unload();
    s_entries.clear();
    gfx::shutdown_instanced_models();
}

void prop_draw(gfx::Pass pass, const char* name, const PropPlace& place, std::initializer_list<PropPart> parts) {
    const Entry* e = &entry(name);
    if (pass == gfx::Pass::Transparent) {
        e = e->glass;
        if (!e || !e->model.ready()) return;
    } else if (!e->model.ready()) {
        draw_box(pass, *e, place);
        return;
    }
    const float radius = e->model.radius()*place.scale;
    const Vector3 center = anim::transform(place.at, Vector3Scale(e->model.center(), place.scale));
    if (!gfx::visible(center, 1.05f*radius)) return;

    const Vector3 eye{g_camera.position.x, g_camera.position.y, g_camera.position.z};
    const float away = Vector3Distance(center, eye) - radius;
    // A malha leve entra quando os detalhes que faltam nela já não têm um pixel. Na sombra de peça grande eles
    // também somem no texel do mapa.
    const bool light = away > 6.0f + 5.0f*radius || (pass == gfx::Pass::Shadow && radius > 2.5f);

    anim::Joint bones[anim::kMaxBones];
    pose_parts(e->model.skeleton(), parts, bones);
    const Matrix m = QuaternionToMatrix(place.at.rotation);
    const float s = place.scale;
    const gfx::ModelInstance instance{{{m.m0*s, m.m4*s, m.m8*s, 0.0f}, {m.m1*s, m.m5*s, m.m9*s, 0.0f}, {m.m2*s, m.m6*s, m.m10*s, 0.0f}},
                                      {place.look.dust, place.look.frost, place.look.scorch, place.look.glow}};
    const float cut = place.built < 1.0f ? place.built*e->size.y : gfx::InstancedModel::kWhole;
    e->model.draw(pass, place.at.position, &instance, 1, bones, light ? std::min(1, e->model.levels() - 1) : 0, cut);
}

bool prop_socket(const char* name, const char* socket, const PropPlace& place, anim::Joint& out) {
    const Entry& e = entry(name);
    const anim::Socket* found = e.model.ready() ? e.model.skeleton().socket(socket) : nullptr;
    if (!found) return false;
    anim::Joint bones[anim::kMaxBones];
    pose_parts(e.model.skeleton(), {}, bones);
    anim::Joint local = bones[found->bone]*found->offset;
    local.position = Vector3Scale(local.position, place.scale);
    out = place.at*local;
    return true;
}

void prop_statues_draw(gfx::Pass pass) {
    for (const PropStatue& statue : g_prop_statues) prop_draw(pass, statue.name, statue.place);
}
