#pragma once

#include "math_core.h"

#include <cstdint>

// ============================================================================
// AÇÕES DO JOGADOR
// ============================================================================
// O jogo pergunta pela ação ("quer pular?"), nunca pela tecla. Esta camada sabe qual aparelho é de quem: teclado e
// mouse, ou um dos controles. Cada jogador tem o seu, e todo o resto do jogo só diz de que jogador está falando.
//
// A leitura é do estado de agora, como key_down(): quem precisa da borda guarda o `prev` dele (act_pressed) ou o
// próprio cronômetro. Trocar uma tecla ou um botão é trocar uma linha da tabela de actions.cpp. Os botões seguem
// docs/design/controle-e-cooperativo.md.

constexpr int kMaxPlayers = 2;

enum class Act : uint8_t {
    // a pé
    Run, Jump, Descend, Interact, Use, UseKey, Aim, Place, SwapWeapon, PrevElement, NextElement, EnterExit,
    Pulse, Scanner, Build, Map, Wheel, Pause, CameraRange, DialIn, DialOut,
    // as raras: tecla própria no teclado, roda de ações no controle
    RepairSuit, Refine, MakeParts, UpgradeModule, UpgradeWeapon, Recall,
    // ao volante
    Handbrake, Headlight, RightRover, RepairRover,
    // campanha
    OptionOne, OptionTwo, SkipScene,
    // menus, construção e mapa
    Up, Down, Left, Right, Confirm, Back, TabLeft, TabRight, Erase, QuickSave, QuickLoad,
    MapMark, MapUnmark, MapClear, MapIn, MapOut, MapPrev, MapNext,
    Count
};

// Auto é quem joga sozinho: vale o que estiver à mão, e as dicas seguem o último usado. Com dois jogadores cada um
// fica preso ao seu.
enum class Device : uint8_t { None, Auto, Desk, Pad1, Pad2, Pad3, Pad4 };

void actions_assign(int player, Device device);
Device actions_assigned(int player);

// Uma vez por quadro, antes de qualquer pergunta. `screen` diz quem recebe a entrada agora (jogo, pausa, mapa...): ao
// trocar, o que está apertado no controle só volta a valer depois de solto. O A que escolheu "Continuar" não vira pulo.
void actions_update(int screen, float dt);

bool act_down(Act act, int player = 0);
bool act_pressed(Act act, bool& prev, int player = 0);  // como key_pressed()
Vec2 act_move(int player = 0);      // x para a direita, y para a frente; no controle o comprimento vai de 0 a 1
Vec2 act_drive(int player = 0);     // x vira para a direita, y acelera (negativo freia e dá ré)
Vec2 act_look(int player = 0);      // analógico da câmera: x para a direita, y para cima, já com zona morta e curva
Vec2 act_choose(int player = 0);    // o mesmo analógico, em linha reta: é ele que aponta na roda de ações
int act_hotbar(int player = 0);     // 0 a 5 = tecla de elemento apertada; -1 = nenhuma

bool uses_pad(int player = 0);      // o que vale agora é um controle: dicas, mira no centro, ajuda de mira
int pad_of(int player = 0);         // qual; -1 = teclado e mouse
void act_let_go(Act act, int player = 0);   // no controle, o botão desta ação só volta a valer depois de solto
bool act_released(Act act, int player = 0); // o controle está aí e o botão desta ação não está sob o dedo, valendo ou não
void act_take_pad(int player = 0);  // as dicas passam ao controle que voltou, sem esperar que ele seja usado

// Segurar repete, nas listas e na barra: um passo ao apertar; após 350 ms, outro a cada 80 ms; após 1,5 s, a cada 30 ms.
struct HoldRepeat {
    bool held = false;
    float wait = 0.0f, since = 0.0f;
    bool step(bool down, float dt);
};

// O controle de alguém sumiu desde a última pergunta: o jogo pausa e avisa. -1 = ninguém.
int take_lost_pad();
// Um controle foi ligado (1) ou desligado (-1) desde a última pergunta, em uso ou não.
int take_pad_news();

// Zona morta radial, com a borda externa folgada, e curva: 1 = reta, 2 = mais fina perto do centro.
Vec2 shape_stick(Vec2 raw, float dead_zone, float curve);

// ============= Para as dicas na tela =============
enum class PadStyle : uint8_t { Xbox, PlayStation };
PadStyle pad_style(int player = 0);
const char* act_key(Act act);       // nome da tecla: "E", "Espaço", "botão esquerdo"
int act_button(Act act);            // GAMEPAD_BUTTON_* ou uma das direções abaixo; 0 = só na roda de ações

// As direções dos analógicos valem como botões nos menus, depois dos GAMEPAD_BUTTON_* (o último é 17).
enum StickButton { kLeftStickUp = 18, kLeftStickRight, kLeftStickDown, kLeftStickLeft };
