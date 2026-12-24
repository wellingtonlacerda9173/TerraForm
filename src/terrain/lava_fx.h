#pragma once

#include "gfx/gfx.h"
#include "terrain/block.h"

namespace terrain {

using LavaBlocks = std::vector<const std::vector<LavaPoint>*>;

// Fração das colunas de cada tipo que solta fumaça, para o total de tufos do mundo ter teto: passando
// disso vira uma parede cinza, e cara.
struct Smoking { float crater = 0.0f, tip = 0.0f; };
Smoking smoking_share(const LavaBlocks& whole_world);

// Brasas perto da câmera e fumaça na cratera e na ponta do rio de lava. Tudo sai do hash da coluna e do
// relógio do jogo: sem partícula guardada e sem tremer de um quadro para o outro. Só no passe transparente.
class LavaFx {
public:
    void draw(const LavaBlocks& visible, const Smoking& smoking, Vector3 eye);
    void unload();

private:
    Texture2D m_puff{};
};

}  // namespace terrain
