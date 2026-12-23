#include "session_state.h"

#include <cstdlib>
#include <vector>

// Dentro de uma funcao porque os registros de escopo global rodam antes de main(), em ordem
// indefinida entre os arquivos: um vetor global poderia ainda nao existir.
static std::vector<SessionEntryBase*>& entries() {
    static std::vector<SessionEntryBase*> list;
    return list;
}

SessionEntryBase::SessionEntryBase() { entries().push_back(this); }

void session_state_capture() {
    for (SessionEntryBase* entry : entries()) entry->capture();
}

void session_state_restore() {
    for (SessionEntryBase* entry : entries()) entry->restore();
    std::srand(1);   // as particulas de mineracao usam rand(); 1 e' a semente de nascenca do C
}
