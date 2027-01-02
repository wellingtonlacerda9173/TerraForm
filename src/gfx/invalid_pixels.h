#pragma once

#include <cstdint>
#include <vector>

// Só para o modo de verificação: o jogo não chama nada daqui.
namespace gfx {

// Pixels da cena em HDR, antes do pós, que nenhuma luz produz. Um só basta: o brilho o espalha pelas reduções e
// ele volta como um quadrado preto enorme. Traz o quadro inteiro da placa.
struct InvalidPixels {
    int nan = 0, infinite = 0, negative = 0;
    int x = -1, y = -1;                     // o primeiro, a partir do alto à esquerda
    float brightest = 0.0f;                 // o maior valor válido; o alvo guarda até 65504
    int total() const { return nan + infinite + negative; }
};
InvalidPixels invalid_pixels();             // do último quadro desenhado

// Estraga estes pixels da cena já desenhada e refaz o pós na janela, sem a interface: mostra o que a tela faria se
// uma conta qualquer desse um valor desses, em qualquer placa. Os bits são de meia precisão, como no alvo.
constexpr uint16_t kHalfNan = 0x7E00, kHalfInfinite = 0x7C00, kHalfMinusInfinite = 0xFC00, kHalfNegative = 0xE3D0;   // -1000
struct BadPixel { int x, y; uint16_t half; };       // a partir do alto à esquerda
void redraw_with(const std::vector<BadPixel>& bad);

}  // namespace gfx
