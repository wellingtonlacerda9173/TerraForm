#include "worldgen/drainage.h"

#include "worldgen/random.h"

#include <functional>
#include <queue>

namespace worldgen {

void route_water(const Grid<float>& height, const Grid<uint8_t>& outlet, uint32_t seed, Drainage& out) {
    // Priority-flood (Barnes et al., 2014): a inundacao entra pelas saidas, sempre pela celula mais
    // baixa. A ordem de visita ja e' a ordem da foz para a nascente.
    constexpr float kSpill = 0.002f;   // desnivel minimo, para uma depressao cheia ainda ter caimento
    enum : uint8_t { kUnseen, kQueued, kDone };

    const int w = height.w, h = height.h;
    const size_t count = height.cells.size();
    out.w = w;
    out.order.clear();
    out.order.reserve(count);
    out.receiver.assign(count, -1);
    out.filled = height.cells;
    std::vector<uint8_t> state(count, kUnseen);

    using Entry = std::pair<float, int>;
    std::vector<Entry> storage;
    storage.reserve(count / 4);
    std::priority_queue<Entry, std::vector<Entry>, std::greater<Entry>> open(std::greater<Entry>(), std::move(storage));
    for (int y = 0; y < h; ++y) {
        for (int x = 0; x < w; ++x) {
            const size_t i = height.index(x, y);
            if (!outlet.cells[i] && x > 0 && y > 0 && x < w - 1 && y < h - 1) continue;
            state[i] = kQueued;
            open.push({out.filled[i], (int)i});
        }
    }

    while (!open.empty()) {
        const int cell = open.top().second;
        open.pop();
        state[(size_t)cell] = kDone;
        out.order.push_back(cell);
        const int x = cell % w, y = cell / w;
        const bool is_outlet = outlet.cells[(size_t)cell] || x == 0 || y == 0 || x == w - 1 || y == h - 1;
        float steepest = -1.0f;
        for (int dy = -1; dy <= 1; ++dy) {
            for (int dx = -1; dx <= 1; ++dx) {
                if ((dx == 0 && dy == 0) || !height.inside(x + dx, y + dy)) continue;
                const int other = cell + dy * w + dx;
                if (state[(size_t)other] == kUnseen) {
                    state[(size_t)other] = kQueued;
                    out.filled[(size_t)other] = std::max(out.filled[(size_t)other], out.filled[(size_t)cell] + kSpill);
                    open.push({out.filled[(size_t)other], other});
                } else if (state[(size_t)other] == kDone && !is_outlet) {
                    // O peso sorteado quebra a preferencia pelas 8 direcoes da grade, que alinharia os
                    // rios em retas de 45 graus.
                    const float run = (dx != 0 && dy != 0) ? 1.41421356f : 1.0f;
                    const float luck = 0.70f + 0.60f * hash01(cell, other, seed);
                    const float slope = (out.filled[(size_t)cell] - out.filled[(size_t)other]) / run * luck;
                    if (slope > steepest) {
                        steepest = slope;
                        out.receiver[(size_t)cell] = other;
                    }
                }
            }
        }
    }
}

}  // namespace worldgen
