#pragma once

#include "gfx/model.h"

// Objeto rígido repetido pela cena, no mesmo GLB de gfx::Model: cada parte móvel é um osso, e todas as cópias que
// estão na mesma pose saem num comando só. Quem usa é src/prop_models.h; o jogo não chama isto direto.
namespace gfx {

// Uma cópia: 3 linhas da matriz que a leva do modelo ao mundo em volta de `origin`, e a aparência.
struct ModelInstance {
    Vector4 rows[3];
    Vector4 look;                           // poeira, gelo, fuligem, brilho
};

class InstancedModel {
public:
    bool load(const char* name);            // assets/models/<name>.glb
    void unload();
    bool ready() const { return !m_levels.empty(); }
    const anim::Skeleton& skeleton() const { return m_skeleton; }
    int levels() const { return (int)m_levels.size(); }
    Vector3 center() const { return m_center; }             // da esfera que contém o modelo em repouso
    float radius() const { return m_radius; }

    // `bones` saem de anim::to_model, no espaço do modelo. Acima de `cut` metros a peça ainda não existe (obra).
    // No passe transparente, a malha inteira é tratada como vidro.
    void draw(Pass pass, Vector3 origin, const ModelInstance* instances, int count, const anim::Joint* bones, int level,
              float cut = kWhole) const;
    static constexpr float kWhole = 1e6f;

private:
    struct Level {
        unsigned vertex_array = 0, buffers[2] = {};
        int index_count = 0;
    };
    anim::Skeleton m_skeleton;
    std::vector<Level> m_levels;
    Vector3 m_center{};
    float m_radius = 0.0f;
};

// Libera os shaders e a memória de cópias. Depois de unload() de todos os modelos.
void shutdown_instanced_models();

}  // namespace gfx
