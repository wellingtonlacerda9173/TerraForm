#pragma once

#include "audio/ear.h"
#include "audio/music.h"

#include <array>

// O jogo visto pelo som, num quadro. Quem decide o que toca so' le isto: os testes montam uma cena 'a mao, sem mundo.
namespace audio {

enum class Ground : uint8_t { Sand, Rock, Ice, Metal, Water, Grass };

struct Source { float x = 0.0f, y = 0.0f, z = 0.0f; bool on = false; };     // o ponto mais perto de cada tipo

struct Scene {
    Ear ear;
    bool title = false, paused = false, dead = false;
    bool in_base = false, night = false;
    float atmosphere = 0.0f;                // 0..1
    float life = 0.0f;                      // 0..1: quanto verde ha' em volta
    bool alive = false;                     // o planeta ja' tem agua ou planta
    int posts = 0;                          // postes do perimetro ja' acesos na historia
    bool panel = false;                     // mapa ou menu de construcao aberto
    bool choosing = false;                  // a campanha espera uma resposta: o radio para, sem som de painel

    // Clima, 0..1
    float wind = 0.0f, storm = 0.0f, rain = 0.0f;
    float storm_near = 0.0f;                // a parede de poeira vindo: 0 longe, 1 em cima

    // Jogador
    bool on_foot = true, on_ground = true, submerged = false;
    Ground ground = Ground::Sand;
    std::array<bool, 2> planted{true, true};
    float run = 0.0f;                       // 0 andando, 1 correndo
    float fall_speed = 0.0f;                // m/s para baixo
    bool jet = false, digging = false;
    float oxygen = 1.0f, health = 1.0f;     // 0..1

    // Rover
    bool driving = false;
    float rover_speed = 0.0f, rover_battery = 1.0f;

    // Luta
    float threat = 0.0f;
    bool boss = false;

    // Perto do jogador
    Source water, lava, volcano, machine;
    float flow = 0.0f;                      // a agua perto: 0 lago, 1 rio
};

// Quanto uma criatura que caca pesa na musica. Soma 1 = luta.
float threat_of(int enemy_type, float distance);

Scene read_scene();                         // dos globais do jogo; em scene.cpp, o unico que os conhece
Moment moment_of(const Scene& scene, bool speaking);

}  // namespace audio
