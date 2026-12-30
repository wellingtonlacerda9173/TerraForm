#pragma once

#include "terrain/materials.h"
#include "terrain/plants.h"
#include "vegetation.h"

namespace terrain {

// Plantas em lote: um desenho por espécie e nível de detalhe. O capim vai em fatias prontas da célula; o resto é
// escolhido um a um. O crescimento, o vento e a passagem entre níveis são contas do shader (plant.glsl).
class PlantDraw {
public:
    void load();
    void unload();

    void resize(int blocks);                    // esquece todos os blocos
    void set(int block, Plants plants, double now);
    void clear(int block);

    struct Scene {
        Vector3 eye{};
        float reach = 0.0f;                     // até onde existe a malha de perto
        int quality = 1;
        double now = 0.0;                       // relógio das animações
        const vegetation::Growth* growth = nullptr;
    };
    void draw(gfx::Pass pass, const Scene& scene);

    int triangles() const { return m_triangles; }       // no último passe opaco
    size_t bytes() const;                       // na placa

private:
    static constexpr int kLods = 3;
    struct Block {
        Plants plants;
        std::vector<double> since;              // de cada bloco do mundo: quando surgiu à vista do jogador
        std::array<Vector2, (size_t)(kCellsPerSide*kCellsPerSide)> cell_height{};   // baixo e alto do tapete
        std::array<Plants::Run, (size_t)kPlantCount> loose{};       // fatia de cada espécie em plants.loose
        Vector3 low{}, high{};                  // do que não é tapete
        bool any = false, seen = false;
    };
    void collect_carpet(const Block& block, int index, const Scene& scene);
    void collect_loose(const Block& block, const Scene& scene, bool shadow, float nearest);
    void pick(const PlantSpot& spot, const Scene& scene, bool shadow, float grown);

    std::vector<Block> m_blocks;
    Model m_models[kPlantCount]{};
    Program m_solid, m_cutout, m_shadow, m_shadow_cutout;
    unsigned m_texture = 0, m_instances = 0;
    size_t m_model_bytes = 0;
    std::vector<PlantSpot> m_buckets[kPlantCount][kLods];
    std::vector<PlantSpot> m_upload;
    float m_reach[kPlantCount]{};                   // alcance no passe em curso
    int m_triangles = 0;
    bool m_ready = false;
};

}  // namespace terrain
