// Modelos das criaturas e do chefe (tools/characters). Confere no arquivo o que o jogo vai supor: nomes de
// ossos e encaixes, limites, pele, simetria e se a IK da marcha alcanca o chao com cada perna.

#include "anim/ik.h"
#include "gfx/model.h"
#include "test_framework.h"

#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <map>
#include <string>
#include <vector>

using namespace anim;

namespace {

struct Creature {
    const char* name;
    int legs;
    size_t triangles[2];
    int bones;
    float height;                           // m, com crista e coroa
    std::vector<const char*> extra_bones, extra_sockets;
};

const std::vector<Creature>& creatures() {
    static const std::vector<Creature> list = {
        {"crawler", 6, {8000, 2000}, 48, 0.35f, {"spine", "tail0", "fan_l", "fan_r"}, {"socket_eye_l", "socket_eye_r"}},
        {"stalker", 2, {18000, 4000}, 48, 2.1f, {"spine0", "spine1", "blade_l", "blade_r", "leg0_toe", "leg1_toe"}, {"socket_eye0_l", "socket_eye0_r"}},
        {"brute", 4, {22000, 5000}, 48, 1.95f, {"spine0", "spine1", "tail0", "gland"}, {"socket_eye_l", "socket_eye_r"}},
        {"alpha", 4, {26000, 6000}, 48, 3.1f, {"spine0", "spine1", "neck1", "tail3", "leg0_toe", "leg3_toe"}, {"socket_eye_l", "socket_eye_r"}},
        {"guardian", 4, {60000, 14000}, 60, 9.0f, {"spine0", "spine1", "tail1", "petal0", "petal1", "petal2", "petal3", "plate0", "plate1", "plate2", "plate3", "plate4", "plate5"},
         {"socket_eye_l", "socket_eye_r"}},
    };
    return list;
}

const gfx::ModelData& model_of(const Creature& creature) {
    static std::map<std::string, gfx::ModelData> cache;
    const auto [it, first] = cache.try_emplace(creature.name);
    if (first) {
        std::string error;
        if (!gfx::read_model(std::string(TERRAFORMA_SOURCE_DIR "/assets/models/characters/") + creature.name + ".glb", it->second, error))
            report_check_failure(__FILE__, __LINE__, std::string(creature.name) + " nao carregou: " + error);
    }
    REQUIRE(it->second.levels.size() == 2);
    return it->second;
}

void check(bool ok, const Creature& creature, const std::string& what) {
    if (!ok) report_check_failure(__FILE__, __LINE__, std::string(creature.name) + ": " + what);
}

std::string leg_bone(int leg, const char* part) { return "leg" + std::to_string(leg) + "_" + part; }

Limb leg_limb(const Skeleton& skeleton, int leg, Vector3 pole) {
    return make_limb(skeleton, leg_bone(leg, "upper").c_str(), leg_bone(leg, "lower").c_str(), leg_bone(leg, "foot").c_str(), pole);
}

std::vector<Joint> pose_to_model(const Skeleton& skeleton, const Pose& pose) {
    std::vector<Joint> world(kMaxBones);
    to_model(skeleton, pose, world.data());
    return world;
}

// Para onde o joelho ja' aponta no repouso.
Vector3 knee_side(const std::vector<Joint>& rest, const Skeleton& skeleton, int leg) {
    const Vector3 a = rest[skeleton.bone(leg_bone(leg, "upper").c_str())].position;
    const Vector3 b = rest[skeleton.bone(leg_bone(leg, "lower").c_str())].position;
    const Vector3 c = rest[skeleton.bone(leg_bone(leg, "foot").c_str())].position;
    const Vector3 way = Vector3Normalize(Vector3Subtract(c, a));
    const Vector3 knee = Vector3Subtract(b, a);
    return Vector3Normalize(Vector3Subtract(knee, Vector3Scale(way, Vector3DotProduct(knee, way))));
}

Vector3 skinned(const gfx::ModelVertex& vertex, const Skeleton& skeleton, const std::vector<Joint>& world) {
    Vector3 at{};
    for (int k = 0; k < 4; ++k) {
        if (vertex.weights[k] == 0) continue;
        const int bone = vertex.bones[k];
        at = Vector3Add(at, Vector3Scale(transform(world[bone]*skeleton.inverse_bind[bone], vertex.position), vertex.weights[k]/255.0f));
    }
    return at;
}

}  // namespace

TEST(criaturas, limites_e_pele) {
    for (const Creature& creature : creatures()) {
        const gfx::ModelData& model = model_of(creature);
        check(model.skeleton.count() <= creature.bones, creature, "ossos demais");
        for (int i = 0; i < model.skeleton.count(); ++i) check(model.skeleton.parents[i] < i, creature, "osso antes do pai");
        for (int level = 0; level < 2; ++level) {
            const auto& [vertices, indices] = model.levels[level];
            check(indices.size()/3 <= creature.triangles[level], creature, "triangulos demais no nivel " + std::to_string(level));
            check(indices.size()/3 > creature.triangles[level]*8/10, creature, "orcamento sobrando no nivel " + std::to_string(level));
            check(vertices.size() < 65536, creature, "vertices demais");
            check(*std::max_element(indices.begin(), indices.end()) < vertices.size(), creature, "indice fora da malha");
            int bad_weight = 0, bad_bone = 0, bad_material = 0, bad_normal = 0;
            float low = 1e9f, high = -1e9f;
            for (const gfx::ModelVertex& vertex : vertices) {
                int total = 0;
                for (int k = 0; k < 4; ++k) {
                    total += vertex.weights[k];
                    bad_bone += vertex.weights[k] > 0 && vertex.bones[k] >= model.skeleton.count();
                }
                bad_weight += std::abs(total - 255) > 1;
                const float material = vertex.material*16.0f - 0.5f;    // convencao do README
                bad_material += std::fabs(material - std::round(material)) > 0.01f || material < 4.5f || material > 8.5f;    // emissivo, quitina, carne e osso
                bad_normal += std::fabs(Vector3Length(vertex.normal) - 1.0f) > 0.02f;
                low = std::min(low, vertex.position.y);
                high = std::max(high, vertex.position.y);
            }
            check(bad_weight == 0, creature, "pesos nao somam 1 em " + std::to_string(bad_weight));
            check(bad_bone == 0, creature, "vertice preso a osso que nao existe");
            check(bad_material == 0, creature, "material fora da convencao em " + std::to_string(bad_material));
            check(bad_normal == 0, creature, "normal sem norma 1 em " + std::to_string(bad_normal));
            check(std::fabs(low) < 0.012f*creature.height, creature, "sola fora do chao: " + std::to_string(low));
            check(std::fabs(high - creature.height) < 0.07f*creature.height, creature, "altura " + std::to_string(high));
        }
    }
}

TEST(criaturas, ossos_e_encaixes) {
    for (const Creature& creature : creatures()) {
        const Skeleton& skeleton = model_of(creature).skeleton;
        for (const char* bone : {"root", "pelvis", "neck", "head", "jaw_l", "jaw_r"}) check(skeleton.bone(bone) >= 0, creature, std::string("falta o osso ") + bone);
        for (const char* bone : creature.extra_bones) check(skeleton.bone(bone) >= 0, creature, std::string("falta o osso ") + bone);
        for (int leg = 0; leg < creature.legs; ++leg)
            for (const char* part : {"hip", "upper", "lower", "foot"}) check(skeleton.bone(leg_bone(leg, part).c_str()) >= 0, creature, "falta " + leg_bone(leg, part));
        check(skeleton.bone(leg_bone(creature.legs, "hip").c_str()) < 0, creature, "perna a mais");
        for (const char* socket : {"socket_muzzle", "socket_core", "socket_hit"}) check(skeleton.socket(socket) != nullptr, creature, std::string("falta ") + socket);
        for (const char* socket : creature.extra_sockets) check(skeleton.socket(socket) != nullptr, creature, std::string("falta ") + socket);
    }
}

// Par = esquerda (+X), impar = direita, contando da frente para tras.
TEST(criaturas, pernas_em_ordem_e_espelhadas) {
    for (const Creature& creature : creatures()) {
        const Skeleton& skeleton = model_of(creature).skeleton;
        const std::vector<Joint> rest = pose_to_model(skeleton, skeleton.rest);
        float previous = 1e9f;
        for (int leg = 0; leg < creature.legs; leg += 2) {
            const Vector3 left = rest[skeleton.bone(leg_bone(leg, "foot").c_str())].position, right = rest[skeleton.bone(leg_bone(leg + 1, "foot").c_str())].position;
            check(left.x > 0.0f, creature, leg_bone(leg, "foot") + " nao esta a esquerda");
            check(Vector3Distance(left, {-right.x, right.y, right.z}) < 1e-3f*creature.height, creature, leg_bone(leg, "foot") + " sem par espelhado");
            check(left.z < previous, creature, "pernas fora da ordem frente-tras");
            previous = left.z;
        }
    }
}

TEST(criaturas, ik_planta_todas_as_pernas) {
    for (const Creature& creature : creatures()) {
        const Skeleton& skeleton = model_of(creature).skeleton;
        const std::vector<Joint> rest = pose_to_model(skeleton, skeleton.rest);
        for (int leg = 0; leg < creature.legs; ++leg) {
            const Vector3 pole = knee_side(rest, skeleton, leg);
            const Limb limb = leg_limb(skeleton, leg, pole);
            const Vector3 foot = rest[limb.end].position;
            const float stride = 0.16f*limb.length;
            for (const Vector3 offset : {Vector3{0.0f, 0.0f, stride}, Vector3{0.0f, 0.0f, -stride}, Vector3{0.0f, stride, 0.5f*stride}, Vector3{0.4f*stride, 0.0f, 0.0f}}) {
                Pose pose = skeleton.rest;
                std::vector<Joint> world = rest;
                const Vector3 target = Vector3Add(foot, offset);
                solve_limb(skeleton, pose, world.data(), limb, target, pole);
                world = pose_to_model(skeleton, pose);
                check(Vector3Distance(world[limb.end].position, target) < 0.02f*limb.length, creature, leg_bone(leg, "foot") + " nao alcanca a passada");
            }
        }
    }
}

// Dobrar as pernas nao pode rasgar: nenhuma aresta estica alem do que a curva de fora de uma junta pede.
TEST(criaturas, dobrar_as_pernas_nao_rasga) {
    for (const Creature& creature : creatures()) {
        const gfx::ModelData& model = model_of(creature);
        const Skeleton& skeleton = model.skeleton;
        const auto& [vertices, indices] = model.levels[0];
        for (const float angle : {-40.0f, 40.0f}) {
            Pose pose = skeleton.rest;
            for (int leg = 0; leg < creature.legs; ++leg) {
                rotate(pose, skeleton.bone(leg_bone(leg, "upper").c_str()), {angle, 0.0f, 0.0f});
                rotate(pose, skeleton.bone(leg_bone(leg, "lower").c_str()), {-angle, 0.0f, 0.0f});
                rotate(pose, skeleton.bone(leg_bone(leg, "foot").c_str()), {0.5f*angle, 0.0f, 0.0f});
            }
            const std::vector<Joint> world = pose_to_model(skeleton, pose);
            std::vector<Vector3> moved(vertices.size());
            std::transform(vertices.begin(), vertices.end(), moved.begin(), [&](const gfx::ModelVertex& vertex) { return skinned(vertex, skeleton, world); });
            float worst = 0.0f;
            for (size_t i = 0; i < indices.size(); ++i) {
                const uint32_t a = indices[i], b = indices[i%3 == 2 ? i - 2 : i + 1];
                worst = std::max(worst, Vector3Distance(moved[a], moved[b]) - Vector3Distance(vertices[a].position, vertices[b].position));
            }
            check(worst < 0.045f*creature.height, creature, "aresta esticou " + std::to_string(worst) + " m com " + std::to_string((int)angle) + " graus");
        }
    }
}

TEST(criaturas, guardiao_abre_petalas_e_solta_placas) {
    const Creature& guardian = creatures().back();
    const gfx::ModelData& model = model_of(guardian);
    const Skeleton& skeleton = model.skeleton;
    const std::vector<Joint> rest = pose_to_model(skeleton, skeleton.rest);
    const Vector3 core = transform(rest[skeleton.socket("socket_core")->bone]*skeleton.socket("socket_core")->offset, {0.0f, 0.0f, 0.0f});
    Pose open = skeleton.rest;
    for (const char* petal : {"petal0", "petal1", "petal2", "petal3"}) rotate(open, skeleton.bone(petal), {110.0f, 0.0f, 0.0f});
    const std::vector<Joint> opened = pose_to_model(skeleton, open);

    std::map<int, int> rigid;
    for (const gfx::ModelVertex& vertex : model.levels[0].vertices) {
        const std::string& owner = skeleton.names[vertex.bones[0]];
        if (owner.rfind("petal", 0) != 0 && owner.rfind("plate", 0) != 0) continue;
        CHECK(vertex.weights[0] >= 254);                // peca solta: nada dela pode ficar preso ao corpo
        rigid[vertex.bones[0]]++;
        if (owner.rfind("petal", 0) != 0) continue;
        const Vector3 at = skinned(vertex, skeleton, opened);
        CHECK(std::hypot(at.x - core.x, at.y - core.y) > 0.75f);    // caminho livre ate' o nucleo
    }
    CHECK_EQ(rigid.size(), (size_t)10);
}
