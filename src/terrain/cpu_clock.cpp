#include "terrain/cpu_clock.h"

#include <chrono>
#include <intrin.h>

// Declaradas à mão: <windows.h> e a raylib têm nomes em conflito.
extern "C" __declspec(dllimport) int __stdcall QueryThreadCycleTime(void* thread, unsigned long long* cycles);
extern "C" __declspec(dllimport) void* __stdcall GetCurrentThread();

namespace terrain {

double thread_cpu_ms() {
    // O contador da thread anda no passo do relógio do processador, medido uma vez contra o do sistema.
    static const double cycles_per_ms = [] {
        using Clock = std::chrono::steady_clock;
        const auto start = Clock::now();
        const unsigned long long first = __rdtsc();
        while (Clock::now() - start < std::chrono::milliseconds(5)) {}
        const double ms = std::chrono::duration<double, std::milli>(Clock::now() - start).count();
        return (double)(__rdtsc() - first)/ms;
    }();
    unsigned long long cycles = 0;
    QueryThreadCycleTime(GetCurrentThread(), &cycles);
    return (double)cycles/cycles_per_ms;
}

}  // namespace terrain
