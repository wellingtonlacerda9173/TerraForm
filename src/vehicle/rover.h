#pragma once

#include "gfx/gfx.h"
#include "physics/physics.h"

#include <vector>

struct Light2D;
struct World;
class SaveReader;
class SaveWriter;

// ============================================================================
// O ROVER
// ============================================================================
// Seis rodas, dois lugares. Fica na vaga ao lado da base e e' liberado depois da missao 3 (no modo livre,
// sempre). V entra e sai; dentro: W/S acelera e freia, A/D vira, Espaco freia de mao, L liga o farol, R
// desvira ou solta, F repara o casco com metal, H volta com ele para a base. Nenhuma missao depende dele, e
// ele nunca prende o jogador: sem bateria ou sem casco ainda anda, devagar. Mas sem bateria acaba o ar da
// cabine, e sem casco os golpes chegam ao jogador.
namespace rover {

// Vai inteiro para o bloco ROVR do save.
struct Saved {
    bool placed = false;                    // ja' foi entregue neste mundo
    physics::Pose pose;                     // do corpo na fisica (ver kModelDrop)
    float battery = 100.0f, hull = 100.0f;  // 0..100
    bool lights = false;
};
void write(SaveWriter& out);
Saved read(SaveReader& in);
void restore(const Saved& saved);           // depois de reset()
void reset();                               // outro mundo: nem rover, nem corpo na fisica

bool available();
bool driving();
bool has_air();                             // ao volante e com bateria: o traje nao gasta oxigenio
constexpr float kAirRefill = 0.5f;          // % de oxigenio do traje por segundo, com o ar ligado
const Saved& state();
float speed();                              // m/s para a frente; negativo de re'
float heading();                            // graus, na convencao de Player::rotation

// Uma vez por quadro, no lugar do passo do jogador quando ele dirige. Roda a fisica dos corpos.
// Verdadeiro = a tecla V era para o rover.
bool update(World& world, float dt, bool use_pressed);

bool in_reach();                            // a pe', ao lado dele
const char* prompt();                       // o que V faz agora; nullptr = nada
bool enter();
void leave();
void bring_home();                          // de volta a' vaga da base
void place_at(float x, float z, float heading_degrees);     // testes e modo de verificacao
void set_battery(float percent);            // idem

void damage(float amount);                  // no casco
bool takes_heat(float dt);                  // na lava, quem queima primeiro e' o casco

// ---- rover_camera.cpp ----
bool camera_apply(float dt);                // falso = o jogador esta' a pe', vale a camera de sempre

// ---- rover_draw.cpp ----
void draw(gfx::Pass pass);
void collect_lights(std::vector<Light2D>& lights);
void unload();

}  // namespace rover
