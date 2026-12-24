#pragma once

namespace terrain {

// Tempo que ESTA thread passou no processador, em ms. Relógio de parede contaria também a espera pela placa e
// pelos outros programas da máquina.
double thread_cpu_ms();

}  // namespace terrain
