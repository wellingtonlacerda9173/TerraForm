#pragma once

#include "math_core.h"

// ============= Camera 3D (terceira pessoa) =============
// A vista aponta SEMPRE para onde o jogador pediu (yaw e pitch), em qualquer lugar. Chao, parede e teto so'
// encurtam a distancia; de perto a camera passa para junto do ombro, e sem lugar nem ali, por cima do capacete.
struct GameCamera {
    Vec3 position;
    Vec3 target;                            // ponto no centro da vista, na altura do jogador
    Vec3 up = {0.0f, 1.0f, 0.0f};

    float distance = 4.8f;                  // zoom pedido pelo jogador
    float yaw = 180.0f;                     // graus, 360 livre
    float pitch = 18.0f;                    // graus: positivo olha para baixo, negativo para o ceu
    // Fixos no codigo: no camera_config.json da versao anterior o piso era -38, e um arquivo antigo traria a trava de volta.
    static constexpr float min_pitch = -75.0f, max_pitch = 80.0f;
    static constexpr float min_distance = 2.2f, max_distance = 90.0f;
    float sensitivity = 0.30f;

    float effective_distance = 4.8f;        // do jogador ate' a camera, depois dos obstaculos
};

extern GameCamera g_camera;

// Distancia (e, se pedido, angulos) de quem acabou de nascer; a camera recomeca sem transicao.
void reset_camera_near_player(bool reset_angles);

// Uma ou mais vezes por quadro, depois de mudar yaw, pitch, distance ou o jogador. Quem anda e' o relogio do jogo.
void update_camera_for_frame();

// Altura dos pes do jogador como a camera a ve: sem o solavanco de degrau, pulo e pouso.
float camera_feet_y();

// Aplicar matriz de view (gluLookAt manual) / projecao perspectiva manual.
void apply_look_at();
// FOV vertical, em graus: o mesmo na projecao, na mira e no que o HUD escreve sobre o mundo. Voando depressa ele abre um
// pouco, com a opcao "Tremor de camera" ligada.
float camera_fov();
void apply_perspective(float fov_degrees, float aspect, float near_plane, float far_plane);

// Projecao MUNDO -> TELA. Inversa de get_mouse_ray_direction, usando o MESMO FOV e a mesma base de
// camera, porque a projecao do jogo e' manual (apply_perspective) - nao ha Camera do raylib, entao
// GetWorldToScreen() nao serve. Devolve false quando o ponto esta atras da camera.
bool world_to_screen(Vec3 world, int win_w, int win_h, float& out_x, float& out_y);

// Calcular direcao do ray a partir da posicao do mouse na tela (usado para mineracao/build).
Vec3 get_mouse_ray_direction(int mouse_x, int mouse_y, int win_w, int win_h);

// Transparencia do bloco que ficou entre a lente e o jogador (1 = opaco), para quem desenha os blocos.
float camera_occluder_alpha_for_tile(int tx, int tz);

// Tremor curto ao levar dano, pousar forte ou ter um impacto perto (opcao "Tremor de camera"). Uma vez por
// quadro de jogo; apply_look_at() aplica o deslocamento.
void camera_shake_update(float dt);
float camera_shake_amount();   // 0 = parada, 1 = o mais forte
void camera_shake_add(float amount);    // tranco de fora: pisao, corpo que cai, explosao

// Definidas em player_physics.cpp.
Vec2 get_player_render_pos();
float get_player_render_y();
