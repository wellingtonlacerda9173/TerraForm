#include "verify_sweep.h"

#include "base_exterior.h"
#include "camera.h"
#include "campaign/campaign.h"
#include "campaign/campaign_state.h"
#include "creatures.h"
#include "game_state.h"
#include "input.h"
#include "interiors.h"
#include "inventory_crafting.h"
#include "math_core.h"
#include "modules_building.h"
#include "noise.h"        // lerp
#include "player_physics.h"
#include "prop_models.h"
#include "raylib_platform.h"
#include "raymath.h"
#include "session_state.h"
#include "terrain_surface.h"
#include "user_paths.h"
#include "vehicle/rover.h"
#include "verify_places.h"
#include "world.h"

#include <algorithm>
#include <cmath>

extern float g_day_time;
extern int g_base_x, g_base_y;
extern float g_temperature, g_co2_level, g_atmosphere;

namespace {

// Sequencias de passo irracional: os quadros se espalham por igual, sem sorteio e sem repetir.
float spread(int frame, float step) {
    const float t = (float)frame * step;
    return t - std::floor(t);
}
float between(float low, float high, int frame, float step) { return lerp(low, high, spread(frame, step)); }

// Dia, tarde, crepusculo e noite, em trechos: a exposicao tem tempo de assentar.
void hour_of(int frame, int frames) {
    constexpr float kHours[] = {0.5f, 0.62f, 0.745f, 1.0f};
    g_day_time = kDayLength * kHours[std::min(4 * frame / frames, 3)];
}

// A pistola atira em metade dos quadros: o clarao ilumina tudo de junto do olho.
void hold_pistol(int frame) {
    g_selected = Block::LaserPistol;
    g_inventory[(int)Block::LaserPistol] = 3;
    simulate_key(KEY_E, frame / 20 % 2 == 1);
}

struct Target {
    float x = 0.0f, z = 0.0f;
    float radius = 1.0f, height = 2.0f;
};

void stand(float x, float z, float lift, float heading) {
    g_player.pos = {x, z};
    g_player.pos_y = terrain_support_y(*g_world, x, z) + lift;
    g_player.vel = {};
    g_player.vel_y = 0.0f;
    g_player.on_ground = lift <= 0.0f;
    g_player.rotation = g_player.target_rotation = heading;
    g_player.hp = 100;
    reset_player_physics_runtime(true);
}

// Jogador em volta do alvo, quase sempre encostado nele, e um quadro em tres no ar: o alto dos domos so' se ve de cima.
void circle(const Target& target, int frame) {
    const float around = 2.0f * kPi * spread(frame, 0.6180340f), near = spread(frame, 0.7548777f);
    const float away = target.radius + 0.7f + 6.0f * near * near;
    const float x = target.x + std::sin(around) * away, z = target.z + std::cos(around) * away;
    if (!g_world->in_bounds(world_to_tile(x), world_to_tile(z))) return;
    const float heading = std::atan2(target.x - x, target.z - z) * RAD2DEG;
    stand(x, z, frame % 3 == 0 ? spread(frame, 0.4142136f) * (target.height + 2.0f) : 0.0f, heading);
    g_camera.yaw = heading + 180.0f + between(-60.0f, 60.0f, frame, 0.8191725f);
    g_camera.pitch = between(-30.0f, 60.0f, frame, 0.5698403f);
    g_camera.distance = between(2.2f, 5.5f, frame, 0.3247180f);
}

Spot open_field() { return nearest_open_ground({g_base_x, g_base_y + 60}, 9); }

void begin(Spot spot) { teleport_player_to(spot.x, spot.z); }

// ============= Base =============

constexpr int kBaseFrames = 720;
void prepare_base() { begin({g_base_x, g_base_y + 36}); }
void sweep_base(int frame) {
    const ExtPiece& piece = kExterior[frame % kExteriorCount];
    hour_of(frame, kBaseFrames);
    hold_pistol(frame);
    circle({(float)g_base_x + piece.dx, (float)g_base_y + piece.dz, piece.radius, piece.height + piece.radius * piece.dome_ratio}, frame);
}

constexpr int kInteriorFrames = 240;
void prepare_interior() {
    int x = 0, z = 0;
    interior_district_center(x, z);
    begin({x, z + 3});
}
void sweep_interior(int frame) {
    int x = 0, z = 0;
    interior_district_center(x, z);
    const InteriorDef& room = kInteriors[frame * kInteriorCount / kInteriorFrames];
    hold_pistol(frame);
    stand((float)x + between((float)room.x0 + 1.0f, (float)room.x1 - 1.0f, frame, 0.6180340f),
          (float)z + between((float)room.z0 + 1.0f, (float)room.z1 - 1.0f, frame, 0.7548777f), 0.0f, 360.0f * spread(frame, 0.2360680f));
    g_camera.yaw = 360.0f * spread(frame, 0.8191725f);
    g_camera.pitch = between(-30.0f, 60.0f, frame, 0.5698403f);
    g_camera.distance = between(2.2f, 5.0f, frame, 0.3247180f);
}

// ============= Modulos =============
// Os que o mundo tiver; num mundo novo, os nove lado a lado, metade deles danificada.

constexpr int kModuleFrames = 540;
void prepare_modules() {
    const Spot at = open_field();
    if (g_modules.empty()) {
        constexpr Block kTypes[] = {Block::SolarPanel, Block::EnergyGenerator, Block::WaterExtractor, Block::OxygenGenerator, Block::Greenhouse,
                                    Block::Workshop, Block::CO2Factory, Block::Habitat, Block::TerraformerBeacon};
        for (int i = 0; i < 18; ++i) {
            Module module;
            module.type = kTypes[i % 9];
            module.x = at.x - 8 + 2 * (i % 9);
            module.y = at.z + 4 * (i / 9);
            module.upgraded = i % 2 == 0;
            if (i >= 9) {
                module.status = ModuleStatus::Damaged;
                module.health = 0.0f;
            }
            g_world->set(module.x, module.y, module.type);
            g_modules.push_back(module);
        }
    }
    begin({at.x, at.z - 6});
}
void sweep_modules(int frame) {
    const Module& module = g_modules[(size_t)frame % g_modules.size()];
    hour_of(frame, kModuleFrames);
    hold_pistol(frame);
    circle({(float)module.x, (float)module.y, 0.7f, 1.6f}, frame);
}

// ============= Toda peca que tem modelo, uma de cada vez =============

constexpr int kPieceViews = 16;
int piece_count() { return (int)prop_list().size(); }
void sweep_pieces(int frame) {
    const PropInfo& info = prop_list()[(size_t)(frame / kPieceViews) % prop_list().size()];
    const Spot at = open_field();
    const float across = std::max(info.size.x, info.size.z), scale = across < 1.0f ? 1.0f / across : 1.0f;
    PropStatue statue{info.name, prop_place({(float)at.x, terrain_surface_y(*g_world, (float)at.x, (float)at.z), (float)at.z}, 0.6f)};
    statue.place.scale = scale;
    g_prop_statues.assign(1, statue);
    hour_of(frame % kPieceViews, kPieceViews);
    hold_pistol(frame);
    circle({(float)at.x, (float)at.z, 0.5f * across * scale, info.size.y * scale}, frame);
}

// ============= Todo vidro, visto em cheio =============
// O reflexo do vidro so' sai do limite onde o olhar bate nele de frente, e numa janela plana isso e' um pixel so'. De
// cada uma sai um raio pela normal; a camera fica em cima dele, virada um pouco para o lado, senao o jogador o taparia.

struct Pane { const char* model; Vector3 at, normal; };
constexpr int kPanesPerModel = 6, kPaneViews = 6;

std::vector<Pane> glass_panes() {
    constexpr int kGlass = 3, kWindow = 9, kClearPane = 10;         // os MAT_* de prop.fs
    std::vector<Pane> panes;
    for (const PropInfo& info : prop_list()) {
        gfx::ModelData data;
        std::string error;
        if (!gfx::read_model(exe_dir() + "assets/models/props/" + info.name + ".glb", data, error)) continue;
        const gfx::ModelData::Level& mesh = data.levels[0];
        std::vector<Pane> all;
        for (size_t i = 0; i + 2 < mesh.indices.size(); i += 3) {
            const gfx::ModelVertex &a = mesh.vertices[mesh.indices[i]], &b = mesh.vertices[mesh.indices[i + 1]], &c = mesh.vertices[mesh.indices[i + 2]];
            const int material = (int)(a.material * 16.0f);
            if (material != kGlass && material != kWindow && material != kClearPane) continue;
            const Vector3 normal = Vector3Normalize(Vector3Add(a.normal, Vector3Add(b.normal, c.normal)));
            if (normal.y > -0.5f) all.push_back({info.name, Vector3Scale(Vector3Add(a.position, Vector3Add(b.position, c.position)), 1.0f / 3.0f), normal});
        }
        const int count = std::min((int)all.size(), kPanesPerModel);
        for (int i = 0; i < count; ++i) panes.push_back(all[(size_t)(spread(i, 0.6180340f) * (float)all.size())]);
    }
    return panes;
}
const std::vector<Pane>& panes() {
    static const std::vector<Pane> list = glass_panes();
    return list;
}

void sweep_glass(int frame) {
    const Pane& pane = panes()[(size_t)(frame / kPaneViews)];
    const int view = frame % kPaneViews;
    const Spot at = open_field();
    const float ground = terrain_surface_y(*g_world, (float)at.x, (float)at.z);
    const PropPlace place = prop_place({(float)at.x, ground, (float)at.z}, 0.6f);
    g_prop_statues.assign(1, PropStatue{pane.model, place});
    hour_of(view, kPaneViews);

    const Vector3 normal = Vector3RotateByQuaternion(pane.normal, place.at.rotation);
    const float away = between(2.6f, 5.0f, frame, 0.7548777f), distance = 2.2f;
    const Vector3 eye = Vector3Add(anim::transform(place.at, pane.at), Vector3Scale(normal, away));
    const float aside = (frame / kPaneViews % 2 ? 30.0f : -30.0f) + between(-4.0f, 4.0f, frame, 0.5698403f);
    const float yaw = std::atan2(normal.x, normal.z) * RAD2DEG + aside;
    // O alvo da camera e' o peito do jogador: nunca abaixo de quem esta' de pe' no chao.
    constexpr float kChest = 1.10f;
    const float wanted = eye.y - distance * std::clamp(normal.y, -0.48f, 0.96f);
    const float chest = std::max(wanted, ground + kChest), pitch = std::asin(std::clamp((eye.y - chest) / distance, -0.5f, 0.98f));
    const float flat = distance * std::cos(pitch), x = eye.x - flat * std::sin(yaw * DEG2RAD), z = eye.z - flat * std::cos(yaw * DEG2RAD);
    stand(x, z, 0.0f, yaw + 180.0f);
    // No primeiro quadro de cada vidro o jogador esta' longe no alto: a altura da camera salta em vez de deslizar.
    g_player.pos_y = chest - kChest + (view == 0 ? 50.0f : 0.0f);
    g_player.on_ground = false;
    reset_player_physics_runtime(true);
    g_camera.yaw = yaw;
    g_camera.pitch = pitch * RAD2DEG;
    g_camera.distance = distance;
}

// ============= Quem se mexe =============

constexpr int kPlayerFrames = 400;
void prepare_field() { begin(open_field()); }
void sweep_player(int frame) {
    hour_of(frame, kPlayerFrames);
    g_selected = Block::LaserPistol;        // na mao, sem atirar: o tiro viraria o corpo para longe da camera
    stand(g_player.pos.x, g_player.pos.y, 0.0f, 0.0f);
    g_camera.yaw = 70.0f * std::sin(0.137f * (float)frame);     // em volta do rosto, com o visor de frente
    g_camera.pitch = between(-36.0f, 60.0f, frame, 0.5698403f);
    g_camera.distance = between(2.2f, 3.4f, frame, 0.3247180f);
}

constexpr int kCreatureFrames = 400;
void sweep_creatures(int frame) {
    constexpr int kEach = kCreatureFrames / kAllEnemyTypes;
    const EnemyType type = (EnemyType)(frame / kEach);
    const Spot at = open_field();
    if (frame % kEach == 0) {
        boss_reset();
        g_creatures.clear();
        begin({at.x, at.z - 9});
        if (type == EnemyType::Guardian) boss_spawn((float)at.x, (float)at.z, true);
        else g_creatures.push_back(make_creature(type, (float)at.x, (float)at.z));
    }
    if (g_creatures.empty()) return;
    const Creature& creature = g_creatures.front();
    hour_of(frame % kEach, kEach);
    circle({creature.x, creature.z, 0.7f * enemy_archetype(type).scale, 1.5f * enemy_archetype(type).scale}, frame);
}

// A primeira noite, junto da eclusa: mirando sobre o ombro e atirando, uma criatura encostada que golpeia, outra que
// cai soltando faiscas, as janelas e os postes acesos atras.
constexpr int kSiegeFrames = 480, kSiegeRound = 60;
void prepare_siege() {
    campaign::start_new_game();
    for (int i = 0; i < 3; ++i) campaign::apply(campaign::Effect::LightPost, (campaign::Site)((int)campaign::Site::Post1 + i));
    campaign::jump_to(3, 2);
    g_day_time = kDayLength * 0.84f;
    begin({g_base_x, g_base_y + 38});
}
void aim_at_the_airlock() {
    hold_pistol(0);
    simulate_mouse_button(MOUSE_BUTTON_RIGHT, true);
    g_camera.yaw = 0.0f;
    g_camera.pitch = 0.0f;
}
void sweep_siege(int frame) {
    const int round = frame / kSiegeRound, step = frame % kSiegeRound;
    const float airlock_x = (float)g_base_x, airlock_z = (float)g_base_y + 26.0f;
    g_day_time = kDayLength * (0.84f + 0.1f * spread(round, 0.6180340f));
    hold_pistol(frame);
    simulate_mouse_button(MOUSE_BUTTON_RIGHT, true);
    g_player.hp = 100;
    if (step == 0) {
        // Do lado de fora, em leque; nas rodadas pares a eclusa fica atras da mira, nas outras atras do jogador.
        const float around = between(-70.0f, 70.0f, round, 0.6180340f) * DEG2RAD, away = between(9.0f, 15.0f, round, 0.7548777f);
        const float x = airlock_x + std::sin(around) * away, z = airlock_z + std::cos(around) * away;
        const float heading = std::atan2(airlock_x - x, airlock_z - z) + (round % 2 ? kPi : 0.0f);
        stand(x, z, 0.0f, heading * RAD2DEG);
        g_camera.yaw = heading * RAD2DEG + 180.0f;
        g_creatures.clear();
        auto place = [&](EnemyType type, float turn, float distance) {
            g_creatures.push_back(make_creature(type, x + std::sin(heading + turn) * distance, z + std::cos(heading + turn) * distance));
            g_creatures.back().hunting = true;
        };
        place(EnemyType::Crawler, 1.2f, 1.5f);
        place(round % 4 < 2 ? EnemyType::Crawler : EnemyType::Stalker, 0.25f, 3.0f);
        place(round % 4 < 2 ? EnemyType::Brute : EnemyType::Alpha, -0.5f, 5.0f);
    }
    if (step == 20 && g_creatures.size() > 1) creatures_explosion(g_creatures[1].x, g_creatures[1].y + 0.3f, g_creatures[1].z, 0.4f, 400);
    g_camera.yaw += 1.5f * std::sin(0.21f * (float)frame);
    g_camera.pitch = between(-15.0f, 25.0f, frame / 6, 0.5698403f);
}

constexpr int kRoverFrames = 320;
void prepare_rover() {
    const Spot at = open_field();
    begin({at.x + 3, at.z});
    rover::place_at((float)at.x, (float)at.z, 30.0f);
}
void sweep_rover(int frame) {
    const Spot at = open_field();
    hour_of(frame, kRoverFrames);
    if (frame == kRoverFrames / 2) {
        stand((float)at.x + 2.2f, (float)at.z, 0.0f, 0.0f);
        if (!rover::enter()) throw SceneError("o rover nao apareceu");
    }
    if (!rover::driving()) {
        circle({(float)at.x, (float)at.z, 1.7f, 2.0f}, frame);
        return;
    }
    simulate_key(KEY_W, true);
    simulate_key(KEY_A, frame / 30 % 2 == 0);
    g_camera.yaw = rover::heading() + 360.0f * spread(frame, 0.0273f);
    g_camera.pitch = between(-10.0f, 60.0f, frame, 0.5698403f);
}

// ============= Lugares =============

constexpr int kWaterFrames = 320;
void prepare_water() {
    const std::vector<Spot> lake = nearest_patch(Block::Water, 400);
    begin(lake.front());
}
void sweep_water(int frame) {
    static std::vector<Spot> lake;
    SESSION_STATE(lake);
    if (lake.empty()) lake = nearest_patch(Block::Water, 400);
    const bool green = frame >= kWaterFrames / 2;       // na segunda metade, o planeta pronto: ceu azul e plantas
    g_temperature = green ? 30.0f : g_temperature;
    g_co2_level = green ? 100.0f : g_co2_level;
    g_atmosphere = green ? 100.0f : g_atmosphere;
    hour_of(frame % (kWaterFrames / 2), kWaterFrames / 2);
    const Spot spot = lake[(size_t)(spread(frame, 0.2360680f) * (float)lake.size())];
    circle({(float)spot.x, (float)spot.z, 0.5f, 1.0f}, frame);
}

constexpr int kSiteFrames = 480;
void sweep_sites(int frame) {
    constexpr int kFirst = (int)campaign::Site::Panel, kSites = campaign::kSiteCount - kFirst;
    const campaign::SitePos site = campaign::site((campaign::Site)(kFirst + frame * kSites / kSiteFrames));
    if (!site.valid()) return;
    hour_of(frame % 16, 16);
    hold_pistol(frame);
    circle({(float)site.x, (float)site.z, 1.5f, 4.0f}, frame);
}

// Em volta de onde o jogador esta': e' a varredura de um save, no lugar em que ele foi gravado.
constexpr int kHereFrames = 400;
Target s_here;
SESSION_STATE(s_here);
void prepare_here() { s_here = {g_player.pos.x, g_player.pos.y, 0.5f, 4.0f}; }
void sweep_here(int frame) {
    hour_of(frame, kHereFrames);
    hold_pistol(frame);
    circle({s_here.x, s_here.z, 0.5f + 20.0f * spread(frame, 0.2360680f), 4.0f}, frame);
}

}  // namespace

void add_sweep_scenes(std::vector<VerifyScene>& scenes) {
    auto add = [&](const char* name, const char* shows, void (*prepare)(), void (*sweep)(int), int frames) {
        VerifyScene scene{name, shows, prepare};
        scene.sweep = sweep;
        scene.sweep_frames = frames;
        scenes.push_back(scene);
    };
    add("varre_base", "varredura: cada peca da base, por fora", prepare_base, sweep_base, kBaseFrames);
    add("varre_interior", "varredura: cada ambiente da base, por dentro", prepare_interior, sweep_interior, kInteriorFrames);
    add("varre_modulos", "varredura: os modulos, inteiros e danificados", prepare_modules, sweep_modules, kModuleFrames);
    add("varre_pecas", "varredura: cada modelo de objeto, sozinho", prepare_field, sweep_pieces, piece_count() * kPieceViews);
    add("varre_vidros", "varredura: cada janela, domo e farol, visto em cheio", prepare_field, sweep_glass, (int)panes().size() * kPaneViews);
    add("varre_jogador", "varredura: o astronauta de frente, atirando", prepare_field, sweep_player, kPlayerFrames);
    add("varre_criaturas", "varredura: os quatro tipos e o Guardiao", prepare_field, sweep_creatures, kCreatureFrames);
    add("varre_cerco", "varredura: de noite junto da eclusa, mirando, atirando e levando golpe", prepare_siege, sweep_siege, kSiegeFrames);
    add("varre_rover", "varredura: o rover parado e dirigido", prepare_rover, sweep_rover, kRoverFrames);
    add("varre_agua", "varredura: o lago, no planeta frio e no pronto", prepare_water, sweep_water, kWaterFrames);
    add("varre_lugares", "varredura: cada lugar da campanha", campaign::start_new_game, sweep_sites, kSiteFrames);
    add("varre_aqui", "varredura: em volta de onde o jogador esta'", prepare_here, sweep_here, kHereFrames);

    VerifyScene barrier{"barreira", "pixels estragados de proposito: a tela sai igual", prepare_siege, aim_at_the_airlock};
    barrier.stain = true;
    scenes.push_back(barrier);
}
