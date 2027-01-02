#pragma once

#include <cstdint>

// Vibração do controle, por evento. Quem vibra é o XInput (Xbox e compatíveis), carregado com o jogo aberto: sem ele,
// ou com outro controle, nada acontece. Com a entrada simulada (testes e verificação) nenhuma ordem sai daqui.
enum class Rumble : uint8_t {
    Dig,        // golpe da ferramenta
    Break,      // o bloco cedeu
    Shot,       // disparo
    Charge,     // a cada quadro, com a pistola carregando; força pela carga
    Hit,        // o disparo acertou
    Hurt,       // dano no jogador
    Land,       // pouso; força pela altura
    Jet,        // a cada quadro, enquanto o jato empurra
    Done,       // interação completa
    Denied,     // recusado: dois toques
    Crash,      // batida do rover; força pela velocidade
    Road,       // a cada quadro, com o rover andando
    Quake,      // o mesmo tranco da câmera (camera_shake_add)
    LowAir,     // oxigênio crítico
    Sample,     // a amostra da tela de ajustes: é a única que vibra fora do jogo correndo
    Count
};

void rumble(Rumble event, float strength = 1.0f, int player = 0);   // strength de 0 a 1
void rumble_update(float dt);       // uma vez por quadro
void rumble_stop();                 // ao fechar o jogo

struct RumbleLevel { float low = 0.0f, high = 0.0f; };              // motor grave e motor agudo, de 0 a 1
RumbleLevel rumble_level(int player = 0);
int rumble_orders();                // ordens já mandadas a um controle de verdade
