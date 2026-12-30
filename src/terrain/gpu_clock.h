#pragma once

#include <array>
#include <deque>
#include <vector>

namespace terrain {

// Quanto a placa gasta em cada parte do solo, por quadro. A resposta é lida quadros depois, sem travar.
class GpuClock {
public:
    enum Part { ShadowGround, ShadowRocks, Ground, Rocks, Water, ShadowPlants, Plants, kParts };

    void begin(Part part);
    void end();
    void next_frame();
    std::array<double, kParts> take_medians();      // em ms, desde a última leitura
    void unload();

private:
    struct Span { unsigned queries[2]; Part part; int frame; };
    unsigned query();
    void collect();
    std::deque<Span> m_spans;
    std::vector<unsigned> m_free;
    std::array<double, kParts> m_sum{};
    std::array<std::vector<double>, kParts> m_samples;
    int m_frame = 0, m_collecting = 0;
};

}  // namespace terrain
