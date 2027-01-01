#include "creatures/rig.h"

#include "creatures.h"
#include "gfx/model.h"
#include "raymath.h"
#include "user_paths.h"

#include <algorithm>
#include <cmath>
#include <string>

namespace creatures {
namespace {

using namespace anim;

bool starts_with(const std::string& text, const char* prefix) { return text.rfind(prefix, 0) == 0; }

Part part_of(const std::string& bone) {
    if (starts_with(bone, "leg")) return Part::Leg;
    if (starts_with(bone, "tail")) return Part::Tail;
    if (starts_with(bone, "head") || starts_with(bone, "jaw") || starts_with(bone, "neck")) return Part::Head;
    if (starts_with(bone, "plate") || starts_with(bone, "petal")) return Part::Shield;
    if (bone == "gland") return Part::Core;
    return Part::Body;
}

RigLeg read_leg(const Rig& rig, int index) {
    const std::string name = "leg" + std::to_string(index) + "_";
    RigLeg leg;
    leg.hip = rig.bone((name + "hip").c_str());
    leg.foot = rig.bone((name + "foot").c_str());
    leg.toe = rig.bone((name + "toe").c_str());
    const Vector3 a = rig.rest[rig.bone((name + "upper").c_str())].position;
    const Vector3 b = rig.rest[rig.bone((name + "lower").c_str())].position;
    const Vector3 c = rig.rest[leg.foot].position;
    const Vector3 way = Vector3Normalize(Vector3Subtract(c, a)), knee = Vector3Subtract(b, a);
    leg.pole = Vector3Normalize(Vector3Subtract(knee, Vector3Scale(way, Vector3DotProduct(knee, way))));
    leg.limb = make_limb(rig.skeleton, (name + "upper").c_str(), (name + "lower").c_str(), (name + "foot").c_str(), leg.pole);
    if (leg.toe >= 0) {
        const Vector3 ball = rig.rest[leg.toe].position;
        leg.contact = {ball.x, 0.0f, ball.z};
        leg.ball = ball.y;
        leg.ankle = Vector3Subtract(c, ball);
    } else {
        const Vector3 down = Vector3RotateByQuaternion({0, 1, 0}, rig.rest[leg.foot].rotation);
        leg.contact = Vector3Add(c, Vector3Scale(down, c.y/std::max(-down.y, 0.3f)));
        leg.contact.y = 0.0f;
        leg.ankle = Vector3Subtract(c, leg.contact);
    }
    return leg;
}

// Caixa e pontos extremos da pele de cada osso, da malha leve.
void measure_skin(Rig& rig, const gfx::ModelData::Level& level) {
    std::vector<std::vector<Vector3>> owned((size_t)rig.skeleton.count());
    for (const gfx::ModelVertex& vertex : level.vertices) {
        const int strongest = (int)(std::max_element(vertex.weights, vertex.weights + 4) - vertex.weights);
        const int bone = vertex.bones[strongest];
        owned[(size_t)bone].push_back(transform(rig.skeleton.inverse_bind[(size_t)bone], vertex.position));
        rig.height = std::max(rig.height, vertex.position.y);
        rig.length = std::max(rig.length, 2.0f*std::fabs(vertex.position.z));
    }
    for (int bone = 0; bone < rig.skeleton.count(); ++bone) {
        std::vector<Vector3>& skin = owned[(size_t)bone];
        if (skin.size() < 8) continue;
        const Part part = part_of(rig.skeleton.names[(size_t)bone]);
        for (int k = 0; k < 14; ++k) {
            const Vector3 way = k < 6 ? Vector3{k == 0 ? 1.0f : k == 1 ? -1.0f : 0.0f, k == 2 ? 1.0f : k == 3 ? -1.0f : 0.0f, k == 4 ? 1.0f : k == 5 ? -1.0f : 0.0f}
                                      : Vector3{(k & 1) ? 1.0f : -1.0f, (k & 2) ? 1.0f : -1.0f, k >= 10 ? 1.0f : -1.0f};
            const Vector3 far = *std::max_element(skin.begin(), skin.end(), [&](Vector3 a, Vector3 b) { return Vector3DotProduct(a, way) < Vector3DotProduct(b, way); });
            rig.points.push_back({bone, far, part == Part::Leg});
        }
        // Espinho e ponta de garra ficam de fora: 3% de cada lado.
        RigBox box{bone, {}, {}, part};
        auto trim = [&](float Vector3::*axis, float& low, float& high) {
            std::sort(skin.begin(), skin.end(), [&](const Vector3& a, const Vector3& b) { return a.*axis < b.*axis; });
            const size_t cut = skin.size()*3/100;
            low = skin[cut].*axis;
            high = skin[skin.size() - 1 - cut].*axis;
        };
        trim(&Vector3::x, box.low.x, box.high.x);
        trim(&Vector3::y, box.low.y, box.high.y);
        trim(&Vector3::z, box.low.z, box.high.z);
        rig.boxes.push_back(box);
    }
}

Rig load_rig(EnemyType type) {
    Rig rig;
    gfx::ModelData model;
    std::string error;
    if (!gfx::read_model(exe_dir() + "assets/models/characters/" + model_name(type) + ".glb", model, error) || model.levels.empty()) {
        TraceLog(LOG_WARNING, "CRIATURA: %s sem modelo (%s)", model_name(type), error.c_str());
        return rig;
    }
    rig.skeleton = std::move(model.skeleton);
    to_model(rig.skeleton, rig.skeleton.rest, rig.rest);
    rig.root = std::max(rig.bone("root"), 0);
    rig.pelvis = rig.bone("pelvis");
    rig.spine0 = rig.bone("spine0") >= 0 ? rig.bone("spine0") : rig.bone("spine");
    rig.spine1 = rig.bone("spine1") >= 0 ? rig.bone("spine1") : rig.spine0;
    rig.neck = rig.bone("neck");
    rig.neck1 = rig.bone("neck1");
    rig.head = rig.bone("head");
    rig.jaw_l = rig.bone("jaw_l");
    rig.jaw_r = rig.bone("jaw_r");
    for (int i = 0; rig.bone(("tail" + std::to_string(i)).c_str()) >= 0; ++i) rig.tail.push_back(rig.bone(("tail" + std::to_string(i)).c_str()));
    for (int i = 0; rig.bone(("leg" + std::to_string(i) + "_hip").c_str()) >= 0; ++i) rig.legs.push_back(read_leg(rig, i));
    rig.height = rig.length = 0.0f;
    measure_skin(rig, model.levels.back());
    rig.hips = rig.rest[rig.pelvis].position.y;
    return rig;
}

}  // namespace

const char* model_name(EnemyType type) {
    static const char* const kNames[] = {"crawler", "stalker", "brute", "alpha", "guardian"};
    return kNames[(int)type];
}

const Rig& rig_of(EnemyType type) {
    static Rig rigs[kAllEnemyTypes];
    static bool loaded[kAllEnemyTypes] = {};
    const int i = (int)type;
    if (!loaded[i]) {
        loaded[i] = true;
        Rig& rig = rigs[i] = load_rig(type);
        // Os ponteiros saem do esqueleto ja' no lugar definitivo.
        rig.muzzle = rig.skeleton.socket("socket_muzzle");
        rig.core = rig.skeleton.socket("socket_core");
        rig.hit = rig.skeleton.socket("socket_hit");
        for (const Socket& socket : rig.skeleton.sockets)
            if (starts_with(socket.name, "socket_eye")) rig.eyes.push_back(&socket);
        static const float kCore[] = {0.067f, 0.10f, 0.213f, 0.18f, 0.75f};      // raio em metros, na ordem de EnemyType
        static const float kHit[] = {0.15f, 0.32f, 0.638f, 0.60f, 2.0f};
        rig.core_radius = kCore[i];
        rig.hit_radius = kHit[i];
        rig.ready = !rig.legs.empty() && rig.muzzle && rig.core && rig.hit && rig.head >= 0;
    }
    return rigs[i];
}

}  // namespace creatures
