#include "gfx/scale.h"

#include <algorithm>
#include <cmath>

namespace gfx {

float DynamicScale::scale(float max_scale) const { return std::clamp(m_scale, kMin, std::max(kMin, max_scale)); }

bool DynamicScale::add(float gpu_ms, float budget_ms, float max_scale) {
    if (m_count < 0) { ++m_count; return false; }
    m_samples[m_count++] = gpu_ms;
    if (m_count < kWindow) return false;
    m_count = 0;
    // Mediana: outro programa na mesma placa estoura quadros isolados.
    std::nth_element(m_samples, m_samples + kWindow/2, m_samples + kWindow);
    const float cost = m_samples[kWindow/2], now = scale(max_scale);

    float next = now;
    if (cost > budget_ms*1.05f) {
        m_calm = 0;
        const float fits = now*std::sqrt(budget_ms/cost);
        next = std::min(now - kStep, std::floor(fits/kStep + 0.01f)*kStep);
    } else {
        // Só sobe se o degrau de cima, no pior caso, ainda couber com sobra: senão ficaria indo e voltando.
        const float up = now + kStep;
        m_calm = cost*(up*up)/(now*now) < budget_ms*0.92f ? m_calm + 1 : 0;
        if (m_calm >= kCalm) {
            next = up;
            m_calm = 0;
        }
    }
    m_scale = next;
    next = scale(max_scale);
    m_scale = next;
    if (std::fabs(next - now) < 0.001f) return false;
    m_count = -kSettle;
    return true;
}

}  // namespace gfx
