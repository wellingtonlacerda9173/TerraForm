#pragma once

#include "flight.h"
#include "math_core.h"

#include <array>
#include <cstdint>
#include <string>

// ============= Player / Physics =============
// Extracted verbatim from main.cpp (original lines ~215-317, 1116-1296, 1942-1958,
// 1978-2692): the Player struct + g_player instance, the physics-runtime types
// (TerrainPhysicsType/PhysicsRayDebug/PhysicsRuntime/PlayerPhysicsInput) + g_physics
// instance, the fixed-timestep collision/movement solver (probe_ground,
// follow_ground, apply_single_physics_step, step_player_physics, etc. — these stay
// `static` inside player_physics.cpp since nothing outside calls them directly), and
// the spawn/respawn functions (spawn_player_at_base, respawn_player_at_base,
// spawn_player_new_game) plus the small approach() easing helper.
//
// This is the last of the world -> camera -> player_physics extraction sequence:
// player_physics.cpp includes world.h (World/g_world, surface_height_at, etc.) and
// camera.h (reset_camera_near_player) as needed, but this header does NOT include
// camera.h — only a forward declaration of World is needed here (functions take it
// by reference), matching the same "owner keeps the definition, users just
// forward-declare or extern" rule used for the world/camera split.
struct World;

struct Player {
    Vec2 pos = {0.0f, 0.0f}; // tile units (X, Z no espaco 3D)
    Vec2 vel = {0.0f, 0.0f}; // tiles/sec (horizontal)
    float w = 0.60f;
    float h = 0.60f;  // Tamanho de colisao (menor para caber entre blocos)
    int hp = 100;
    
    // === SISTEMA 3D - ALTURA E PULO ===
    float pos_y = 1.0f;       // Altura atual (Y no espaco 3D)
    float vel_y = 0.0f;       // Velocidade vertical
    bool on_ground = false;   // Se esta no chao
    bool can_jump = true;     // Pode pular (evita pulo infinito)
    float ground_height = 0.0f; // Altura do chao sob o jogador
    
    // Rotacao continua (graus, 0 = Norte, 90 = Leste, 180 = Sul, 270 = Oeste)
    float rotation = 180.0f;       // Rotacao atual
    float target_rotation = 180.0f; // Rotacao alvo (para suavizacao)
    
    // Compatibilidade com sistema antigo (calculado a partir de rotation)
    int facing_dir = 2;      // 0=Norte, 1=Leste, 2=Sul, 3=Oeste
    
    float walk_timer = 0.0f; // For walk animation
    float anim_frame = 0.0f; // General animation counter
    bool is_mining = false;
    float mine_anim = 0.0f;
    bool is_moving = false;  // Se esta andando (baseado na velocidade - inclui deslizar)
    // Suavizado 0..1: 1 = andando de verdade (input ativo), 0 = parado ou so' deslizando
    // por inercia (ex.: gelo, soltou o movimento mas o corpo ainda tem velocidade residual).
    // Usado pra escalar o ciclo de passada (bob/peso/balanco de perna) - sem isso as pernas
    // continuavam fazendo o gesto de andar mesmo com o jogador parado, so' escorregando.
    float walk_blend = 0.0f;

    // === JETPACK ===
    bool jetpack_active = false;  // Jato aceso, tambem no freio de pouso
    float jetpack_fuel = 100.0f;  // Combustivel do jetpack (0-100)
    float jetpack_flame_anim = 0.0f; // Animacao da chama
    bool landing_assist_active = false;     // freio de pouso (flight.h)
    
    // Movimento suave
    float speed_mult = 1.0f;  // Multiplicador de velocidade (acelera gradualmente)
};

// O unico Player do jogo. Definido (nao-static) em player_physics.cpp; main.cpp continua
// acessando g_player diretamente (render, UI, mineracao, save/load etc.) atraves desta
// declaracao extern - mesmo padrao de g_world/g_camera nos estagios anteriores.
extern Player g_player;

enum class TerrainPhysicsType : uint8_t {
    Normal = 0,
    Ice,
    Sand,
    Stone,
    Mud,
    Water,
};

struct PhysicsRayDebug {
    Vec3 from = {0.0f, 0.0f, 0.0f};
    Vec3 to = {0.0f, 0.0f, 0.0f};
    bool hit = false;
};

struct PhysicsRuntime {
    float accumulator = 0.0f;
    float alpha = 0.0f;

    Vec2 prev_pos = {0.0f, 0.0f};
    float prev_pos_y = 0.0f;
    float prev_rotation = 180.0f;

    Vec2 render_pos = {0.0f, 0.0f};
    float render_pos_y = 0.0f;
    float render_rotation = 180.0f;

    float jump_buffer_timer = 0.0f;
    float coyote_timer = 0.0f;
    bool jump_was_held = false;

    bool stepped = false;
    // Quanto SUBTRAIR da altura desenhada quando ela muda de uma vez (aterro, buraco que encheu, descer
    // de um bloco baixo). A fisica muda pos_y na hora - obrigatorio, o substep seguinte precisa da altura real
    // pra colidir - e so o render acompanha com atraso. Decai a zero em step_player_physics.
    float step_visual_offset = 0.0f;
    bool hit_x = false;
    bool hit_z = false;
    bool sliding = false;

    Flight flight;              // zerado por reset_player_physics_runtime(): nao sobrevive a respawn nem teleporte

    // True no frame em que o jogador esta gastando combustivel de jetpack pra SAIR da agua. Libera o
    // teto da superficie (ver float_in_water): sem isso, longe da margem a agua vira prisao.
    bool water_exit_thrust = false;

    // Escalando uma margem alta para sair da agua (ver update_bank_climb), e ate' onde.
    bool bank_climbing = false;
    float bank_climb_top = 0.0f;

    // Altura do ultimo lugar em que dava para ficar de pe. O barranco que se sobe andando conta daqui.
    float climb_base_y = 0.0f;
    TerrainPhysicsType terrain = TerrainPhysicsType::Normal;
    std::string terrain_name = "Normal";
    bool submerged = false; // Cabeca abaixo da superficie da agua (dreno extra de O2 do traje)
    // Fonte UNICA da verdade de "o jogador esta NADANDO" - diferente de "o chao embaixo e' agua",
    // que e' verdade em qualquer altitude sobre um tile de agua. Quem desenha/mira deve ler ISTO,
    // nunca re-derivar via surface_block_at: era essa re-derivacao que desenhava o jogador afundado
    // 0.57 e sem sombra enquanto ele voava por cima da agua. Nadando na superficie, pos_y e' a
    // superficie. No raso, onde da' pe, isto e' falso e pos_y e' o leito (g_physics.terrain diz Water).
    bool in_water = false;
    Vec3 ground_normal = {0.0f, 1.0f, 0.0f};
    Vec2 collision_normal = {0.0f, 0.0f};

    std::array<PhysicsRayDebug, 8> debug_rays = {};
    int debug_ray_count = 0;

    // Poeira do freio de pouso e do impacto de meteoro: quando o tempo recomeca, a camera treme (camera.cpp).
    float landing_dust_timer = 0.0f;
    Vec3 landing_dust_pos = {0.0f, 0.0f, 0.0f};
    float landing_dust_intensity = 1.0f;    // 0..1
};

struct PlayerPhysicsInput {
    Vec2 move = {0.0f, 0.0f};
    bool has_move = false;
    bool run = false;
    bool jump_pressed = false;
    bool jump_held = false;
    bool jump_released = false;
    bool descend_held = false; // Nadar pra baixo/mergulhar (so tem efeito dentro d'agua)
    float pace = 1.0f;         // fracao da velocidade: a inclinacao do analogico; no teclado, sempre inteira
};

// O unico PhysicsRuntime do jogo. Definido (nao-static) em player_physics.cpp; main.cpp
// continua lendo g_physics diretamente (HUD de debug em F3, desenho dos raios de debug,
// leitura de jump_was_held no polling de input) atraves desta declaracao extern - so
// perdeu o "static" que tinha em main.cpp porque agora e lida de duas unidades de
// traducao.
extern PhysicsRuntime g_physics;

void reset_player_physics_runtime(bool clear_timers = true);
void step_player_physics(const PlayerPhysicsInput& input, float frame_dt);

// Easing helper generico (aproxima "cur" de "target" em no maximo "max_delta"). Usado
// pelo solver de fisica acima e tambem pelo smoothing de g_cam_pos em main.cpp.
float approach(float cur, float target, float max_delta);

// ============= Spawn / Respawn =============
void spawn_player_at_base();
void respawn_player_at_base(const char* death_reason);
void spawn_player_new_game(World& world);

// Teleporte generico pra coordenadas arbitrarias (as portas entre a base e os interiores).
void teleport_player_to(int x, int y);

// So' a posicao: parado, de pe, sobre o que houver no ponto - solo, obstaculo ou superficie da agua,
// nunca dentro. Quem teleporta chama tambem reset_player_physics_runtime().
void stand_player_at(const World& world, float x, float z);

// set_dome_barrier_side() foi REMOVIDO junto com a barreira cilindrica invisivel da cupula - ver o
// comentario longo em player_physics.cpp. As paredes da base agora sao blocos de verdade com vaos
// reais, entao nao existe mais "lado logico" nenhum pra manter em sincronia.

// Definidas em player_physics.cpp (leem g_physics.render_pos/render_pos_y); camera.cpp
// (e o resto de main.cpp) continuam chamando-as atraves desta declaracao. camera.h ja
// forward-declara as duas de forma identica (nao gera conflito - duplicated non-
// conflicting extern declarations across TUs sao permitidas em C++); mantidas aqui
// tambem, ja que este e o modulo dono da definicao agora.
Vec2 get_player_render_pos();
float get_player_render_y();

// Posicao (mundo) da ponta do cano da Pistola de Laser quando equipada - replica com
// fidelidade total o offset de mao/bob/natacao usado por main.cpp pra desenhar a arma na
// mao. Usada por creatures.cpp (origem visual do traco/flash do tiro) e por main.cpp
// (fonte unica, evita duplicar a formula no bloco de desenho da arma).
Vec3 get_weapon_muzzle_pos();
