#pragma once

#include "worldgen/grid.h"
#include "worldgen/layout.h"

namespace worldgen {

// Cota da planicie da base. Alta o bastante para o fundo do canion ainda ficar acima de zero, onde a
// mineracao para de cavar.
constexpr float kPlainLevel = 92.0f;

// O relevo enquanto e' construido, em celulas de 2 m.
struct Terrain {
    Frame frame;
    Grid<float> height;      // metros
    Grid<float> softness;    // 0 = a erosao nao mexe, 1 = cede facil
    Grid<float> max_slope;   // tangente que o material sustenta sem desmoronar
    Grid<float> strata;      // 0..1: rocha sedimentar, que aflora em camadas
    Grid<float> volcanic;    // 0..1: entorno de vulcao
    Grid<float> dune;        // 0..1: coberto de areia solta
    Grid<float> lava;        // metros para dentro da margem do derrame; positivo = lava viva
    Grid<float> polar;       // 0..1: calota, onde a neve se segura

    explicit Terrain(const Layout& layout);
};

// ---- Formas grandes, na ordem em que sao aplicadas ----
void lay_plains(Terrain& terrain, const Layout& layout, int workers);
void add_ranges(Terrain& terrain, const Layout& layout, int workers);
void add_volcanoes(Terrain& terrain, const Layout& layout, int workers);
void add_mesas(Terrain& terrain, const Layout& layout, int workers);
void carve_canyon(Terrain& terrain, const Layout& layout, float depth, int workers);
void stamp_crater(Terrain& terrain, const Crater& crater, uint32_t seed);
void add_rock_knolls(Terrain& terrain, const Layout& layout);
void add_dunes(Terrain& terrain, const Layout& layout, int workers);
void scatter_small_craters(Terrain& terrain, const Layout& layout);
void pour_lava(Terrain& terrain, const Layout& layout, int workers);

// Onde os interiores sao construidos: uma caixa plana, que sem isto viraria um corte reto na paisagem.
void flatten_district(Terrain& terrain, const Layout& layout);

// Leito com largura e cota proprias em cada ponto. Usado por afluentes, vales de rio e rios de lava.
struct ChannelNode {
    Point p;
    float bed;               // cota do fundo, em metros
    float half_width;        // metade da largura do fundo
};
void carve_channel(Terrain& terrain, const std::vector<ChannelNode>& nodes, float side_slope, float reach,
                   uint32_t seed, int workers);

}  // namespace worldgen
