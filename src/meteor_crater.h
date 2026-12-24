#pragma once

struct World;

// Impacto de meteoro centrado na coluna (ix, iz): tigela lisa de 4 m com borda elevada de 1 m, nucleo de
// lava que esfria, veios de ferro expostos e pedras arremessadas em volta. Agua, base e modulos ficam
// como estavam. Quem chama escolhe o lugar - a zona proibida em volta da base e' de update_meteors().
void carve_meteor_crater(World& world, int ix, int iz);

// Quanto o impacto muda a altura do solo a `distance` metros do centro.
float meteor_crater_offset(float distance);
