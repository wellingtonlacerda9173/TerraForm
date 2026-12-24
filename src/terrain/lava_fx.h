#pragma once

#include "gfx/gfx.h"
#include "terrain/block.h"

namespace terrain {

// Brasas perto da câmera e fumaça na cratera e na ponta do rio de lava. Tudo sai do hash da coluna e do
// relógio do jogo: sem partícula guardada e sem tremer de um quadro para o outro. Só no passe transparente.
class LavaFx {
public:
    void draw(const std::vector<const std::vector<LavaPoint>*>& blocks, Vector3 eye);
    void unload();

private:
    Texture2D m_puff{};
};

}  // namespace terrain
