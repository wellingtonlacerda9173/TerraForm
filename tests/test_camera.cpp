// A câmera de terceira pessoa: a vista é sempre a que o jogador pediu, e obstáculo só encurta a distância.
//
// Relato do dono: "a câmera está prendendo a visão de cima ou de baixo". A versão antiga forçava a vista para cima do
// jogador perto de construção, barranco e buraco.

#include "test_framework.h"

#include "actions.h"
#include "aim_camera.h"
#include "camera.h"
#include "config_io.h"
#include "config_types.h"
#include "game_clock.h"
#include "game_state.h"
#include "input.h"
#include "interiors.h"
#include "inventory_crafting.h"
#include "modules_building.h"
#include "player_physics.h"
#include "raylib_platform.h"
#include "terrain_surface.h"
#include "vehicle/rover.h"
#include "world.h"
#include "world_slots.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <fstream>
#include <functional>
#include <random>
#include <string>
#include <vector>

extern GameSettings g_settings;
extern int g_base_x, g_base_y;

namespace {

constexpr int kSize = 128, kMid = kSize/2, kFloorUnits = 40;
constexpr float kFloor = (float)kFloorUnits*kHeightScale;

void fill(int x0, int z0, int x1, int z1, int height_units) {
    for (int z = z0; z <= z1; ++z)
        for (int x = x0; x <= x1; ++x) {
            g_world->set_ground(x, z, Block::Dirt);
            g_world->set_height(x, z, (int16_t)height_units);
        }
}

void stack(int x, int z, int layers) {
    for (int i = 0; i < layers; ++i) g_world->stack_push(x, z, Block::Stone);
}

void stand_at(float x, float z) {
    stand_player_at(*g_world, x, z);
    reset_player_physics_runtime(true);
    reset_camera_near_player(true);
}

void make_plain() {
    delete g_world;
    g_world = new World(kSize, kSize, 1, false);
    fill(0, 0, kSize - 1, kSize - 1, kFloorUnits);
    g_player = Player{};
    stand_at((float)kMid, (float)kMid);
}

void play(float seconds, float step = 1.0f/60.0f) {
    for (int i = 0; i < (int)std::lround(seconds/step); ++i) {
        game_clock_advance();
        update_camera_for_frame();
    }
}

Vec3 view() { return vec3_normalize(vec3_sub(g_camera.target, g_camera.position)); }
float seen_pitch() { return -std::asin(std::clamp(view().y, -1.0f, 1.0f))*RAD2DEG; }
float seen_yaw() { return std::atan2(-view().x, -view().z)*RAD2DEG; }

// Quanto a lente está dentro do solo, da água ou de um bloco, em metros.
float buried() {
    const Vec3& eye = g_camera.position;
    float deepest = -1e9f;
    for (const Vec2& side : {Vec2{0, 0}, Vec2{0.1f, 0}, Vec2{-0.1f, 0}, Vec2{0, 0.1f}, Vec2{0, -0.1f}})
        deepest = std::max(deepest, terrain_rest_y(*g_world, eye.x + side.x, eye.z + side.y) - eye.y);
    return deepest;
}

struct Place {
    const char* name;
    std::function<void()> make;
};

const Place kTightPlaces[] = {
    {"campo aberto", make_plain},
    {"encostado numa parede alta", [] {
        make_plain();
        for (int x = kMid - 8; x <= kMid + 8; ++x) stack(x, kMid + 1, 6);
    }},
    {"canto de duas paredes", [] {
        make_plain();
        for (int i = -8; i <= 8; ++i) {
            stack(kMid + i, kMid + 1, 6);
            if (i != 1) stack(kMid + 1, kMid + i, 6);
        }
    }},
    {"buraco de uma coluna", [] {
        make_plain();
        fill(kMid, kMid, kMid, kMid, kFloorUnits - 16);
        stand_at((float)kMid, (float)kMid);
    }},
    {"buraco de tres colunas", [] {
        make_plain();
        fill(kMid - 1, kMid - 1, kMid + 1, kMid + 1, kFloorUnits - 24);
        stand_at((float)kMid, (float)kMid);
    }},
    {"pe do barranco", [] {
        make_plain();
        fill(0, kMid + 2, kSize - 1, kSize - 1, kFloorUnits + 30);
        stand_at((float)kMid, (float)kMid);
    }},
    {"poco de blocos", [] {
        make_plain();
        for (int z = -1; z <= 1; ++z)
            for (int x = -1; x <= 1; ++x)
                if (x || z) stack(kMid + x, kMid + z, 5);
    }},
};

void make_base() {
    delete g_world;
    g_world = new World(1024, 512, 1, false);
    std::fill(g_world->heightmap.begin(), g_world->heightmap.end(), (int16_t)kFloorUnits);
    spawn_player_new_game(*g_world);
}

const World& planet() {
    static const World made(kWorldWidth, kWorldHeight, 42);
    return made;
}

}  // namespace

// ============================================================================ a vista é do jogador

TEST(camera, inclinacao_e_sempre_a_pedida) {
    for (const Place& place : kTightPlaces) {
        place.make();
        for (float pitch = -75.0f; pitch <= 80.0f; pitch += 15.5f) {
            for (int turn = 0; turn < 8; ++turn) {
                CASE(place.name << ", inclinacao " << pitch << ", giro " << turn*45);
                g_camera.pitch = pitch;
                g_camera.yaw = (float)turn*45.0f;
                play(1.0f);
                CHECK_NEAR(g_camera.pitch, pitch, 1e-3f);
                CHECK_NEAR(seen_pitch(), pitch, 0.1f);
                CHECK_NEAR(std::remainder(seen_yaw() - g_camera.yaw, 360.0f), 0.0f, 0.5f);
                CHECK_LE(buried(), 0.0f);
            }
        }
    }
}

TEST(camera, encostado_na_base_a_vista_tambem_e_livre) {
    make_base();
    for (int side = 0; side < 16; ++side) {
        const float angle = 2.0f*kPi*(float)side/16.0f;
        // De fora para dentro, até encostar.
        float away = 60.0f;
        while (away > 4.0f && terrain_support_y(*g_world, (float)g_base_x + std::cos(angle)*(away - 0.5f), (float)g_base_y + std::sin(angle)*(away - 0.5f)) < kFloor + 1.5f) away -= 0.25f;
        stand_at((float)g_base_x + std::cos(angle)*away, (float)g_base_y + std::sin(angle)*away);
        for (const float pitch : {-60.0f, -20.0f, 5.0f, 24.0f, 70.0f}) {
            for (int turn = 0; turn < 6; ++turn) {
                CASE("lado " << side << ", inclinacao " << pitch << ", giro " << turn*60);
                g_camera.pitch = pitch;
                g_camera.yaw = (float)turn*60.0f;
                play(1.0f);
                CHECK_NEAR(seen_pitch(), pitch, 0.1f);
                CHECK_LE(buried(), 0.0f);
            }
        }
    }
}

TEST(camera, olha_quase_a_pino_para_o_ceu_e_para_os_pes) {
    CHECK_LE(GameCamera::min_pitch, -74.0f);
    CHECK_GE(GameCamera::max_pitch, 79.0f);
}

// O astronauta não tapa o céu: a cabeça dele sai do meio da imagem, no chão e no ar.
TEST(camera, astronauta_nao_tapa_o_ceu) {
    for (const float height : {0.0f, 20.0f}) {
        for (const float pitch : {-42.0f, -60.0f, -75.0f}) {
            CASE("a " << height << " m do chao, inclinacao " << pitch);
            make_plain();
            g_player.pos_y += height;
            reset_player_physics_runtime(true);
            g_camera.pitch = pitch;
            play(1.0f);
            const Vec2 at = get_player_render_pos();
            for (const float up : {1.2f, 1.7f}) {
                const Vec3 part = vec3_normalize(vec3_sub({at.x, get_player_render_y() + up, at.y}, g_camera.position));
                CHECK_LE(vec3_dot(part, view()), std::cos(30.0f*DEG2RAD));
            }
            CHECK_LE(buried(), 0.0f);
        }
    }
}

TEST(camera, no_campo_aberto_vale_o_zoom_pedido) {
    make_plain();
    for (const float distance : {2.2f, 4.8f, 12.0f, 40.0f}) {
        CASE("zoom " << distance);
        g_camera.distance = distance;
        g_camera.pitch = 30.0f;
        play(3.0f);
        CHECK_NEAR(g_camera.effective_distance, distance, 0.15f);
    }
}

// ============================================================================ onde a câmera cabe

TEST(camera, nunca_dentro_do_chao_numa_volta_em_200_lugares) {
    start_world_from_copy(planet());
    std::mt19937 random(7);
    std::uniform_real_distribution<float> unit(0.0f, 1.0f);
    for (int place = 0; place < 200; ++place) {
        // Metade em volta da base, onde há construção; metade no mapa inteiro.
        const float reach = place % 2 ? 70.0f : 700.0f;
        const float x = (float)g_base_x + reach*(2.0f*unit(random) - 1.0f), z = (float)g_base_y + reach*(2.0f*unit(random) - 1.0f);
        stand_at(x, z);
        g_camera.pitch = -75.0f + 155.0f*unit(random);
        g_camera.distance = 2.2f + 10.0f*unit(random);
        CASE("lugar " << place << " (" << x << ", " << z << "), inclinacao " << g_camera.pitch << ", zoom " << g_camera.distance);
        float deepest = -1e9f, off = 0.0f;
        for (int i = 0; i < 180; ++i) {
            g_camera.yaw += 2.0f;
            play(1.0f/60.0f);
            deepest = std::max(deepest, buried());
            off = std::max(off, std::fabs(seen_pitch() - g_camera.pitch));
        }
        CHECK_LE(deepest, 0.0f);
        CHECK_LE(off, 0.1f);
    }
}

TEST(camera, distancia_muda_sem_salto) {
    for (const Place& place : kTightPlaces) {
        for (const float pitch : {-30.0f, 0.0f, 20.0f, 45.0f}) {
            CASE(place.name << ", girando com inclinacao " << pitch);
            place.make();
            g_camera.pitch = pitch;
            play(1.0f);
            float last = g_camera.effective_distance, worst = 0.0f;
            for (int i = 0; i < 360; ++i) {
                g_camera.yaw += 2.0f;       // 120 graus por segundo
                play(1.0f/60.0f);
                worst = std::max(worst, std::fabs(g_camera.effective_distance - last));
                last = g_camera.effective_distance;
            }
            CHECK_LE(worst, 0.60f);
        }
    }
    for (const Place& place : kTightPlaces) {
        CASE(place.name << ", de cima para baixo");
        place.make();
        float last = 0.0f, worst = 0.0f;
        for (int i = 0; i < 310; ++i) {
            g_camera.pitch = 80.0f - 0.5f*(float)i;
            play(1.0f/60.0f);
            if (i > 0) worst = std::max(worst, std::fabs(g_camera.effective_distance - last));
            last = g_camera.effective_distance;
        }
        CHECK_LE(worst, 0.60f);
    }
}

// Parada, a imagem não treme: nada na câmera realimenta a própria câmera.
TEST(camera, parada_fica_parada) {
    for (const Place& place : kTightPlaces) {
        for (const float pitch : {-75.0f, -38.0f, -10.0f, 24.0f, 80.0f}) {
            CASE(place.name << ", inclinacao " << pitch);
            place.make();
            g_camera.pitch = pitch;
            play(4.0f);
            const Vec3 at = g_camera.position;
            float moved = 0.0f;
            for (int i = 0; i < 60; ++i) {
                play(1.0f/60.0f);
                moved = std::max(moved, vec3_length(vec3_sub(g_camera.position, at)));
            }
            CHECK_LE(moved, 0.01f);
        }
    }
}

TEST(camera, interiores_a_camera_fica_embaixo_do_teto) {
    make_base();
    for (int room = 0; room < kInteriorCount; ++room) {
        stand_at((float)(kInteriorDistrictX + kInteriors[room].spawn_x), (float)(kInteriorDistrictZ + kInteriors[room].spawn_z));
        g_camera.distance = 30.0f;
        for (const float pitch : {-40.0f, 10.0f, 24.0f, 60.0f, 80.0f}) {
            for (int turn = 0; turn < 6; ++turn) {
                CASE(kInteriors[room].name << ", inclinacao " << pitch << ", giro " << turn*60);
                g_camera.pitch = pitch;
                g_camera.yaw = (float)turn*60.0f;
                play(1.0f);
                CHECK_LE(g_camera.position.y, interior_ceiling_at(g_camera.position.x, g_camera.position.z) - 0.1f);
                CHECK(interior_at(g_camera.position.x, g_camera.position.z) >= 0);
                CHECK_LE(buried(), 0.0f);
            }
        }
    }
}

// Com o capacete no teto, o ombro e o ponto sobre ele ficavam acima do forro, e a lente saía da sala.
TEST(camera, voando_no_teto_dos_interiores_a_camera_continua_na_sala) {
    constexpr float kGap = 0.25f, kHead = 1.6f;
    make_base();
    g_state = GameState::Playing;
    g_inventory[(int)Block::LaserPistol] = 1;
    const auto touch = [](bool pad) {       // vale o último aparelho usado
        for (const bool down : {true, false}) {
            if (pad) simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_X, down ? 0.6f : 0.0f);
            else simulate_key(KEY_LEFT_CONTROL, down);
            game_clock_advance();
            actions_update(0, 1.0f/60.0f);
        }
        REQUIRE(uses_pad() == pad);
    };
    for (const bool pad : {false, true})
        for (const bool aiming : {false, true}) {
            touch(pad);
            g_selected = aiming ? Block::LaserPistol : Block::Stone;
            simulate_mouse_button(MOUSE_BUTTON_RIGHT, aiming && !pad);
            simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_TRIGGER, aiming && pad ? 1.0f : 0.0f);
            for (int room = 0; room < kInteriorCount; ++room) {
                stand_at((float)(kInteriorDistrictX + kInteriors[room].spawn_x), (float)(kInteriorDistrictZ + kInteriors[room].spawn_z));
                float over = -1e9f, closest = 1e9f;
                for (const float pitch : {-75.0f, -40.0f, 0.0f, 40.0f, 80.0f})
                    for (int turn = 0; turn < 6; ++turn) {
                        CASE(kInteriors[room].name << ", controle " << pad << ", mirando " << aiming << ", inclinacao " << pitch << ", giro " << turn*60);
                        for (int i = 0; i < 40; ++i) {
                            g_player.pos_y = interior_ceiling_at(g_player.pos.x, g_player.pos.y) - 1.8f;
                            g_player.vel_y = 0.0f;
                            g_physics.render_pos_y = g_physics.prev_pos_y = g_player.pos_y;
                            g_physics.flight.airborne = true;
                            game_clock_advance();
                            actions_update(0, 1.0f/60.0f);
                            aim_camera_update(1.0f/60.0f);
                            g_camera.pitch = pitch;
                            g_camera.yaw = (float)turn*60.0f;
                            update_camera_for_frame();
                        }
                        REQUIRE(aim_camera_active() == aiming);
                        const Vec3& eye = g_camera.position;
                        CHECK_LE(eye.y, interior_ceiling_at(eye.x, eye.z) - kGap + 1e-3f);
                        CHECK_LE(buried(), 0.0f);
                        CHECK_NEAR(seen_pitch(), pitch, 0.1f);
                        const float from_head = vec3_length(vec3_sub(eye, {g_player.pos.x, g_player.pos_y + kHead, g_player.pos.y}));
                        CHECK_GE(from_head, 0.45f);         // e não dentro do capacete
                        over = std::max(over, eye.y - interior_ceiling_at(eye.x, eye.z));
                        closest = std::min(closest, from_head);
                    }
                if (std::getenv("CAMERA_DIARIO")) std::printf("      %s, controle %d, mirando %d: %.2f m acima do teto, a %.2f m da cabeca\n", kInteriors[room].name, pad, aiming, over, closest);
            }
        }
}

TEST(camera, ao_volante_a_vista_tambem_e_livre) {
    World plain(512, 512, 7, false);
    std::fill(plain.heightmap.begin(), plain.heightmap.end(), (int16_t)kFloorUnits);
    start_world_from_copy(plain);
    rover::place_at(256.0f, 256.0f, 0.0f);
    stand_at(258.5f, 256.0f);
    REQUIRE(rover::enter());
    play(0.5f);
    for (float pitch = -75.0f; pitch <= 80.0f; pitch += 15.5f) {
        CASE("inclinacao " << pitch);
        g_camera.pitch = pitch;
        play(1.0f);
        CHECK_NEAR(g_camera.pitch, pitch, 1e-3f);
        CHECK_NEAR(seen_pitch(), pitch, 0.1f);
        CHECK_LE(buried(), -0.3f);
    }

    // Andando, a camera volta sozinha para tras do rover, mas na inclinacao que o jogador deixou.
    g_camera.pitch = -30.0f;
    g_camera.yaw = rover::heading() + 100.0f;
    simulate_key(KEY_W, true);
    for (int i = 0; i < 6*60; ++i) {
        rover::update(*g_world, 1.0f/60.0f, false);
        play(1.0f/60.0f);
    }
    simulate_key(KEY_W, false);
    CHECK_GE(rover::speed(), 2.0f);
    CHECK_NEAR(seen_pitch(), -30.0f, 0.1f);
    CHECK_NEAR(std::remainder(g_camera.yaw - rover::heading() - 180.0f, 360.0f), 0.0f, 5.0f);
}

// Com controle, porque sem janela nao ha' cursor para mirar; a camera sobre o ombro e' a mesma.
TEST(camera, com_controle_e_mirando_a_vista_tambem_e_livre) {
    const auto run = [](float seconds) {
        for (int i = 0; i < (int)std::lround(60.0f*seconds); ++i) {
            actions_update(0, 1.0f/60.0f);
            aim_camera_update(1.0f/60.0f);
            play(1.0f/60.0f);
        }
    };
    g_state = GameState::Playing;
    g_selected = Block::LaserPistol;
    make_plain();
    for (const float stick : {0.0f, 0.6f, 0.0f}) {
        simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_X, stick);
        run(0.1f);
    }
    REQUIRE(uses_pad());
    for (const bool aiming : {false, true}) {
        for (const Place& place : kTightPlaces) {
            place.make();
            simulate_pad_axis(0, GAMEPAD_AXIS_LEFT_TRIGGER, aiming ? 1.0f : 0.0f);
            run(1.0f);
            REQUIRE(aim_camera_active() == aiming);
            for (const float pitch : {-75.0f, -40.0f, 0.0f, 60.0f, 80.0f}) {
                CASE(place.name << ", mirando " << aiming << ", inclinacao " << pitch);
                g_camera.pitch = pitch;
                run(1.0f);
                CHECK_NEAR(g_camera.pitch, pitch, 1e-2f);
                CHECK_NEAR(seen_pitch(), pitch, 0.1f);
                CHECK_LE(buried(), 0.0f);
            }
        }
    }
}

TEST(camera, mesma_sensacao_a_30_60_e_144_quadros) {
    // Encostado na parede, virando de costas para ela: a câmera se aproxima e depois volta.
    const auto trace = [](float step) {
        game_clock_use_fixed_step(step);
        kTightPlaces[1].make();
        g_camera.yaw = 180.0f;
        play(1.0f, step);
        std::vector<float> out;
        for (const float yaw : {0.0f, 180.0f}) {
            g_camera.yaw = yaw;
            for (int i = 0; i < 3; ++i) {
                play(0.2f, step);
                out.push_back(g_camera.effective_distance);
            }
        }
        return out;
    };
    const std::vector<float> at60 = trace(1.0f/60.0f);
    for (const float fps : {30.0f, 145.0f}) {
        const std::vector<float> other = trace(1.0f/fps);
        for (size_t i = 0; i < at60.size(); ++i) {
            CASE(fps << " quadros, medida " << i);
            CHECK_NEAR(other[i], at60[i], 0.25f);
        }
    }
}

// ============================================================================ voando

TEST(camera, no_voo_vem_um_pouco_atras_e_abre_a_vista) {
    for (const bool shake : {true, false}) {
        CASE("tremor de camera " << shake);
        make_plain();
        g_settings.camera_shake = shake;
        g_player.pos = {8.0f, (float)kMid};
        g_player.pos_y += 10.0f;
        reset_player_physics_runtime(true);
        reset_camera_near_player(true);
        play(0.5f);
        const float still = camera_fov();
        float worst = 0.0f, last = still, lag = 0.0f;
        const auto run = [&](float seconds, const PlayerPhysicsInput& input) {
            for (int i = 0; i < (int)std::lround(seconds*60.0f); ++i) {
                step_player_physics(input, 1.0f/60.0f);
                play(1.0f/60.0f);
                // A vista da' para o norte e o voo vai para leste: o atraso e' o quanto o corpo saiu do eixo dela.
                lag = get_player_render_pos().x - g_camera.position.x;
                worst = std::max(worst, std::fabs(camera_fov() - last));
                last = camera_fov();
            }
        };
        PlayerPhysicsInput fly;
        fly.move = {1.0f, 0.0f};
        fly.has_move = fly.run = fly.jump_held = true;
        run(3.0f, fly);
        CHECK_GE(lag, 0.3f);
        CHECK_LE(lag, 1.4f);
        if (shake) CHECK_NEAR(camera_fov() - still, 6.0f, 1.5f);
        else CHECK_EQ(camera_fov(), still);
        run(6.0f, {});
        REQUIRE(g_player.on_ground);
        CHECK_NEAR(lag, 0.0f, 0.02f);
        CHECK_NEAR(camera_fov(), still, 0.2f);
        CHECK_LE(worst, 0.5f);
    }
}

// ============================================================================ ajustes em disco

// O dono tem na pasta de dados um camera_config.json da versão anterior, com a trava escrita nele.
TEST(camera, config_antigo_nao_traz_a_trava_de_volta) {
    const std::string old = R"({ "spawn_distance": 4.2, "open_pitch": 26.0, "semi_pitch": 50.0, "cave_pitch": 72.0,
        "emergency_pitch": 87.0, "semi_target_lift": 0.46, "min_pitch": -38.0, "max_pitch": 60.0, "pitch_lerp": 0.14 })";
    const std::string path = test_data_dir() + "camera_config.json";
    // Com e sem a versão atual escrita: nem um arquivo que ainda vale traz a trava.
    for (const std::string& text : {old, "{ \"config_version\": " + std::to_string(kConfigVersion) + "," + old.substr(1)}) {
        std::ofstream(path, std::ios::trunc) << text;
        reload_camera_config();
        kTightPlaces[3].make();
        for (const float pitch : {-75.0f, 0.0f, 80.0f}) {
            CASE("inclinacao " << pitch);
            g_camera.pitch = std::clamp(pitch, g_camera.min_pitch, g_camera.max_pitch);
            play(1.0f);
            CHECK_NEAR(seen_pitch(), pitch, 0.1f);
        }
    }
    std::remove(path.c_str());
    reload_camera_config();
}
