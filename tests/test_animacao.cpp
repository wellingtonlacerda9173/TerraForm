// Esqueleto, IK, mistura e marcha do personagem. Nada aqui precisa de placa de video: o modelo e' lido do
// arquivo e a pose e' conferida osso por osso.

#include "anim/biped.h"
#include "gfx/model.h"
#include "test_framework.h"

#include "raymath.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <new>

using namespace anim;

// Conta o que e' alocado enquanto um teste pede.
static size_t s_allocations = 0;
void* operator new(size_t size) {
    ++s_allocations;
    if (void* memory = std::malloc(size ? size : 1)) return memory;
    throw std::bad_alloc();
}
void operator delete(void* memory) noexcept { std::free(memory); }
void operator delete(void* memory, size_t) noexcept { std::free(memory); }

namespace {

const gfx::ModelData& astronaut() {
    static gfx::ModelData model;
    static std::string error;
    static const bool loaded = gfx::read_model(TERRAFORMA_SOURCE_DIR "/assets/models/characters/astronaut.glb", model, error);
    if (!loaded) report_check_failure(__FILE__, __LINE__, "astronauta nao carregou: " + error);
    REQUIRE(loaded);
    return model;
}

float length_of(Quaternion q) { return std::sqrt(q.x*q.x + q.y*q.y + q.z*q.z + q.w*q.w); }

float flat(float, float) { return 0.0f; }
float slope(float x, float) { return 0.25f*x; }

constexpr float kFrame = 1.0f/60.0f;

struct Walker {
    const Skeleton& skeleton = astronaut().skeleton;
    Biped body;
    BipedInput input;

    explicit Walker(GroundHeight ground = flat) {
        REQUIRE(body.setup(skeleton));
        input.ground = ground;
        input.yaw = 90.0f;                  // +X
    }

    void step(Vector3 velocity, float dt = kFrame) {
        input.position = Vector3Add(input.position, Vector3Scale(velocity, dt));
        input.position.y = input.ground(input.position.x, input.position.z);
        body.update(dt, input);
    }
};

// As botas de verdade: os vertices da sola, com a mesma pele que a placa calcula. Mede o que se ve', sem
// supor em que ponto do pe' a marcha gira.
struct Soles {
    struct Point { gfx::ModelVertex vertex; int side; bool touching = false; Vector3 since{}; };
    std::vector<Point> points;
    float slip = 0.0f;                      // maior caminho de um vertice enquanto encosta no chao
    float gap = 0.0f;                       // maior vao entre o chao e a sola de um pe' apoiado
    float sink = 0.0f;                      // quanto a sola entrou no chao

    Soles() {
        const Skeleton& skeleton = astronaut().skeleton;
        for (const gfx::ModelVertex& vertex : astronaut().levels[1].vertices)
            if (vertex.position.y < 0.012f) points.push_back({vertex, vertex.position.x > 0.0f ? 0 : 1});
        REQUIRE(points.size() > 20);
        REQUIRE(skeleton.rest.count > 0);
    }

    void measure(const Walker& walker) {
        const Skeleton& skeleton = walker.skeleton;
        float lowest[2] = {1.0f, 1.0f};
        for (Point& point : points) {
            Vector3 at{};
            for (int k = 0; k < 4; ++k) {
                if (point.vertex.weights[k] == 0) continue;
                const int bone = point.vertex.bones[k];
                const Joint skin = walker.body.bones()[bone]*skeleton.inverse_bind[bone];
                at = Vector3Add(at, Vector3Scale(transform(skin, point.vertex.position), point.vertex.weights[k]/255.0f));
            }
            at = Vector3Add(at, walker.body.origin());
            const float height = at.y - walker.input.ground(at.x, at.z);
            lowest[point.side] = std::min(lowest[point.side], height);
            const bool touches = height < 0.005f;
            if (touches && !point.touching) point.since = at;
            if (touches) slip = std::max(slip, std::hypot(at.x - point.since.x, at.z - point.since.z));
            point.touching = touches;
        }
        for (int side = 0; side < 2; ++side) {
            sink = std::max(sink, -lowest[side]);
            if (walker.body.gait().foot(side).planted) gap = std::max(gap, lowest[side]);
        }
    }
};

float cycles_over(float speed, float distance, float dt) {
    Walker walker;
    while (walker.input.position.x < 6.0f) walker.step({speed, 0.0f, 0.0f}, dt);
    const float from = walker.input.position.x;
    float cycles = 0.0f, last = walker.body.gait().phase();
    while (walker.input.position.x - from < distance) {
        walker.step({speed, 0.0f, 0.0f}, dt);
        const float phase = walker.body.gait().phase();
        cycles += phase - last + (phase < last ? 1.0f : 0.0f);
        last = phase;
    }
    return cycles;
}

}  // namespace

// ============= Modelo =============

TEST(animacao, modelo_tem_os_ossos_e_os_niveis) {
    const gfx::ModelData& model = astronaut();
    CHECK_EQ(model.skeleton.count(), 27);
    for (const char* bone : {"root", "pelvis", "spine", "chest", "neck", "head", "backpack"}) CHECK(model.skeleton.bone(bone) >= 0);
    for (const char* bone : {"clavicle", "upperarm", "forearm", "hand", "fingers", "thumb", "thigh", "shin", "foot", "toe"}) {
        CHECK(model.skeleton.bone((std::string(bone) + "_l").c_str()) >= 0);
        CHECK(model.skeleton.bone((std::string(bone) + "_r").c_str()) >= 0);
    }
    for (int i = 0; i < model.skeleton.count(); ++i) CHECK(model.skeleton.parents[i] < i);

    REQUIRE(model.levels.size() == 2);
    CHECK(model.levels[0].indices.size() > 3*model.levels[1].indices.size());
    for (const gfx::ModelData::Level& level : model.levels) {
        CHECK(*std::max_element(level.indices.begin(), level.indices.end()) < level.vertices.size());
        for (const gfx::ModelVertex& vertex : level.vertices) {
            const int total = vertex.weights[0] + vertex.weights[1] + vertex.weights[2] + vertex.weights[3];
            if (std::abs(total - 255) <= 1) continue;
            CHECK_EQ(total, 255);
            break;
        }
    }
}

TEST(animacao, modelo_tem_os_encaixes) {
    const Skeleton& skeleton = astronaut().skeleton;
    for (const char* socket : {"socket_headlamp_l", "socket_headlamp_r", "socket_nozzle_l", "socket_nozzle_r", "socket_visor",
                               "socket_fuel_gauge", "socket_status_light", "socket_weapon_r", "socket_tool_r"})
        CHECK(skeleton.socket(socket) != nullptr);
    REQUIRE(skeleton.socket("socket_weapon_r"));
    CHECK_EQ(skeleton.socket("socket_weapon_r")->bone, skeleton.bone("hand_r"));
}

TEST(animacao, modelo_ausente_devolve_erro) {
    gfx::ModelData model;
    std::string error;
    CHECK(!gfx::read_model("nao_existe.glb", model, error));
    CHECK(!error.empty());
}

// ============= IK e mistura =============

TEST(animacao, ik_alcanca_o_alvo) {
    const Skeleton& skeleton = astronaut().skeleton;
    const Limb leg = make_limb(skeleton, "thigh_l", "shin_l", "foot_l", {0.0f, 0.0f, 1.0f});
    Joint rest[kMaxBones];
    to_model(skeleton, skeleton.rest, rest);
    const Vector3 hip = rest[leg.upper].position;
    for (const Vector3 way : {Vector3{0.0f, -1.0f, 0.0f}, Vector3{0.1f, -0.8f, 0.5f}, Vector3{-0.2f, -0.7f, -0.5f}, Vector3{0.0f, -0.2f, 1.0f}}) {
        for (const float reach : {0.45f, 0.7f, 0.95f}) {
            Pose pose = skeleton.rest;
            Joint world[kMaxBones];
            to_model(skeleton, pose, world);
            const Vector3 target = Vector3Add(hip, Vector3Scale(Vector3Normalize(way), reach*leg.length));
            CHECK_NEAR(solve_limb(skeleton, pose, world, leg, target, {0.0f, 0.0f, 1.0f}), 0.0f, 0.0005f);
            to_model(skeleton, pose, world);        // a pose sozinha tem que dar no mesmo lugar
            CHECK_NEAR(Vector3Distance(world[leg.end].position, target), 0.0f, 0.001f);
            CHECK_NEAR(Vector3Distance(world[leg.lower].position, hip), Vector3Distance(rest[leg.lower].position, hip), 0.0005f);
        }
    }
}

TEST(animacao, ik_respeita_o_comprimento) {
    const Skeleton& skeleton = astronaut().skeleton;
    const Limb leg = make_limb(skeleton, "thigh_r", "shin_r", "foot_r", {0.0f, 0.0f, 1.0f});
    Pose pose = skeleton.rest;
    Joint world[kMaxBones];
    to_model(skeleton, pose, world);
    const Vector3 hip = world[leg.upper].position;
    const float missing = solve_limb(skeleton, pose, world, leg, Vector3Add(hip, {0.0f, -2.0f*leg.length, 0.0f}), {0.0f, 0.0f, 1.0f});
    const float reached = Vector3Distance(world[leg.end].position, hip);
    CHECK(reached <= leg.length);
    CHECK(reached > 0.98f*leg.length);
    CHECK_NEAR(missing, 2.0f*leg.length - reached, 0.001f);
}

TEST(animacao, mistura_preserva_quaternio_unitario) {
    const Skeleton& skeleton = astronaut().skeleton;
    const Pose a = make_pose(skeleton, {{"spine", {40, 10, -5}}, {"upperarm_l", {170, 0, 60}}, {"head", {0, 80, 0}}});
    const Pose b = make_pose(skeleton, {{"spine", {-30, 0, 25}}, {"upperarm_l", {-60, 40, 0}}, {"head", {0, -80, 0}}});
    Mask arm;
    add_branch(skeleton, arm, "clavicle_l", 0.7f);
    for (float t = 0.0f; t <= 1.0f; t += 0.125f) {
        Pose whole = a, masked = a;
        blend(whole, b, t);
        blend(masked, b, t, arm);
        for (int i = 0; i < skeleton.count(); ++i) {
            CHECK_NEAR(length_of(whole.local[i].rotation), 1.0f, 0.0001f);
            CHECK_NEAR(length_of(masked.local[i].rotation), 1.0f, 0.0001f);
        }
        const int head = skeleton.bone("head");         // fora da mascara: nao muda
        CHECK_NEAR(QuaternionToEuler(masked.local[head].rotation).y, QuaternionToEuler(a.local[head].rotation).y, 0.0001f);
    }
    // Quaternios opostos sao a mesma rotacao.
    const Quaternion q = from_degrees({25, 50, 75});
    CHECK_NEAR(length_of(blend(q, {-q.x, -q.y, -q.z, -q.w}, 0.5f)), 1.0f, 0.0001f);
}

// ============= Marcha =============

TEST(animacao, passo_proporcional_a_distancia) {
    for (const float speed : {1.4f, 4.8f, 8.0f}) {
        const float one = cycles_over(speed, 10.0f, kFrame);
        CHECK(one > 1.0f);
        CHECK_NEAR(cycles_over(speed, 20.0f, kFrame), 2.0f*one, 0.12f);
        CHECK_NEAR(cycles_over(speed, 10.0f, 1.0f/144.0f), one, 0.12f);     // o relogio nao entra na conta
    }
    CHECK(cycles_over(1.4f, 10.0f, kFrame) > cycles_over(8.0f, 10.0f, kFrame));     // correndo, passada maior
}

TEST(animacao, parado_o_ciclo_nao_anda) {
    Walker walker;
    for (int i = 0; i < 60; ++i) walker.step({3.0f, 0.0f, 0.0f});
    for (int i = 0; i < 90; ++i) walker.step({0.0f, 0.0f, 0.0f});
    const float phase = walker.body.gait().phase();
    for (int i = 0; i < 120; ++i) walker.step({0.0f, 0.0f, 0.0f});
    CHECK_NEAR(walker.body.gait().phase(), phase, 0.0001f);
    CHECK(walker.body.gait().foot(0).planted && walker.body.gait().foot(1).planted);
}

TEST(animacao, pe_apoiado_nao_desliza) {
    const struct { const char* name; Vector3 velocity; GroundHeight ground; } cases[] = {
        {"parado", {0.0f, 0.0f, 0.0f}, flat},           {"andando", {1.4f, 0.0f, 0.0f}, flat},
        {"trote", {4.8f, 0.0f, 0.0f}, flat},            {"correndo", {8.0f, 0.0f, 0.0f}, flat},
        {"de costas", {-1.8f, 0.0f, 0.0f}, flat},       {"de lado", {0.0f, 0.0f, 1.8f}, flat},
        {"ladeira", {3.0f, 0.0f, 0.0f}, slope},
    };
    for (const auto& c : cases) {
        Walker walker(c.ground);
        Soles soles;
        for (float t = 0.0f; t < 1.5f; t += kFrame) walker.step(c.velocity);
        for (float t = 0.0f; t < 6.0f; t += kFrame) {
            walker.step(c.velocity);
            soles.measure(walker);
        }
        std::printf("    %-10s deslize %.4f m, vao %.4f m, entrou %.4f m\n", c.name, soles.slip, soles.gap, soles.sink);
        CHECK_LE(soles.slip, 0.02f);                    // metros por passo
        CHECK_LE(soles.gap, 0.02f);                     // apoiado e' encostado: sem isto o deslize nao diria nada
        CHECK_LE(soles.sink, 0.02f);
    }
}

TEST(animacao, voando_o_tronco_inclina_primeiro_e_as_pernas_depois) {
    Walker walker;
    walker.input.grounded = false;
    walker.input.in_flight = walker.input.flying = true;
    walker.input.thrust = 0.6f;
    // Graus para a frente (+X) entre dois ossos, de baixo para cima.
    const auto lean_of = [&](const char* low, const char* high) {
        const Joint* bones = walker.body.bones();
        const Vector3 way = Vector3Subtract(bones[walker.skeleton.bone(high)].position, bones[walker.skeleton.bone(low)].position);
        return std::atan2(way.x, way.y)*RAD2DEG;
    };
    const auto torso = [&] { return lean_of("pelvis", "chest"); };
    const auto legs = [&] { return 0.5f*(lean_of("shin_l", "pelvis") + lean_of("shin_r", "pelvis")); };
    const auto fly = [&](float seconds, Vector3 velocity, float lean) {
        walker.input.lean = {lean, 0.0f, 0.0f};
        for (int i = 0; i < (int)std::lround(seconds/kFrame); ++i) walker.step(velocity);
    };

    fly(2.0f, {}, 0.0f);
    float least = 1e9f, most = -1e9f;
    for (int i = 0; i < 600; ++i) {
        fly(kFrame, {}, 0.0f);
        least = std::min(least, torso());
        most = std::max(most, torso());
    }
    CHECK_GE(most - least, 0.5f);       // equilibra-se...
    CHECK_LE(most - least, 5.0f);       // ...sem enjoar

    const float still_torso = torso(), still_legs = legs();
    fly(0.2f, {1.0f, 0.0f, 0.0f}, 26.0f);
    CHECK_GE(torso() - still_torso, 10.0f);
    CHECK_LE(legs() - still_legs, torso() - still_torso - 6.0f);
    fly(2.0f, {10.0f, 0.0f, 0.0f}, 26.0f);
    CHECK_GE(torso() - still_torso, 20.0f);
    CHECK_GE(legs() - still_legs, 20.0f);       // arrastam atras

    fly(0.6f, {6.0f, 0.0f, 0.0f}, -26.0f);      // freando
    CHECK_LE(torso() - still_torso, -12.0f);
}

TEST(animacao, mesma_entrada_mesma_pose) {
    Walker a, b;
    for (int i = 0; i < 240; ++i) {
        for (Walker* walker : {&a, &b}) {
            walker->input.grounded = i < 120 || i > 160;
            if (i == 200) walker->body.hurt({1.0f, 0.0f, 0.0f}, 1.0f);
            walker->step({i < 100 ? 4.8f : 1.0f, 0.0f, 0.0f});
        }
    }
    CHECK(std::memcmp(a.body.bones(), b.body.bones(), sizeof(Joint)*a.skeleton.count()) == 0);
}

TEST(animacao, quadro_nao_aloca) {
    Walker walker;
    walker.input.hands = Hands::OneHanded;
    walker.input.raised = true;
    walker.input.target = {40.0f, 1.5f, 3.0f};
    walker.step({4.8f, 0.0f, 0.0f});
    const size_t before = s_allocations;
    for (int i = 0; i < 300; ++i) {
        walker.input.swimming = i > 200;
        walker.step({4.8f, 0.0f, 0.0f});
        walker.body.socket("socket_weapon_r");
    }
    CHECK_EQ(s_allocations - before, (size_t)0);
}
