#pragma once

#include "worldgen/grid.h"

#include <cstdint>
#include <vector>

namespace worldgen {

// A composicao do planeta: o que existe e onde, antes de qualquer relevo.
//
// Metros a partir do centro do mapa, sempre com o frio ao norte (-z). O espelhamento entra so' na hora
// de gravar no World, entao nenhuma etapa precisa saber para que lado este mundo foi virado.

struct MountainRange {
    std::vector<Point> spine;
    float half_width;
    float peak;             // altura do pico mais alto sobre o entorno
};

struct ShieldVolcano {
    Point center;
    float radius;
    float height;
    float caldera;          // raio do lago de lava
};

struct CinderCone {
    Point center;
    float radius;
    float height;
};

struct Crater {
    Point center;
    float radius;
    float depth;            // do terreno original ao fundo
    float rim;              // altura da borda
    float age;              // 0 = recente, 1 = quase apagada pela erosao
    bool central_peak;
};

struct Lake {
    Point center;
    float radius;
    bool always_frozen;     // fundo de cratera na sombra: gelo mesmo fora do lado frio
};

struct Region {
    Point center;
    float half_x;
    float half_z;
};

struct Layout {
    uint32_t seed;
    int columns_x;
    int columns_z;
    bool flip_x;
    bool flip_z;

    Point landing;                       // onde a base pousa
    Point district;                      // canto reservado aos interiores (interiors.h): fica plano
    std::vector<MountainRange> ranges;   // a primeira e' a maior
    ShieldVolcano volcano;
    std::vector<CinderCone> cones;
    Crater great_crater;
    std::vector<Crater> craters;         // as medias, das mais velhas para as mais novas
    std::vector<Point> canyon;           // eixo do canion, da borda do mapa para dentro
    std::vector<Lake> lakes;             // a primeira e' o grande lago congelado
    Region mesas;
    Region dunes;
    std::vector<Point> outcrops;         // rocha exposta em volta da base, onde nascem os veios garantidos

    float half_x() const { return (float)columns_x * 0.5f; }
    float half_z() const { return (float)columns_z * 0.5f; }
    bool contains(Point p, float margin) const {
        return std::fabs(p.x) < half_x() - margin && std::fabs(p.z) < half_z() - margin;
    }
};

Layout make_layout(uint32_t seed, int columns_x, int columns_z, float mountain_height, float volcano_height);

// Curva suave passando pelos pontos, amostrada a cada `step` metros.
std::vector<Point> smooth_path(const std::vector<Point>& control, float step);

// Distancia de um ponto a uma linha quebrada, com a posicao ao longo dela.
struct PathHit {
    float distance;
    float along;            // metros desde o inicio
    float side;             // -1 ou +1: de que lado do caminho
    int segment;
    float t;                // 0..1 dentro do segmento
};
PathHit nearest_on_path(const std::vector<Point>& path, Point p);

}  // namespace worldgen
