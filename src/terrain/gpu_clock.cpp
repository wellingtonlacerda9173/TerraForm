#include "terrain/gpu_clock.h"

#include "gfx/gl.h"

#include <algorithm>

namespace terrain {

unsigned GpuClock::query() {
    if (m_free.empty()) {
        m_free.resize(8);
        glGenQueries(8, m_free.data());
    }
    const unsigned id = m_free.back();
    m_free.pop_back();
    return id;
}

void GpuClock::begin(Part part) {
    m_spans.push_back({{query(), query()}, part, m_frame});
    glQueryCounter(m_spans.back().queries[0], GL_TIMESTAMP);
}

void GpuClock::end() { glQueryCounter(m_spans.back().queries[1], GL_TIMESTAMP); }

void GpuClock::next_frame() {
    ++m_frame;
    collect();
}

void GpuClock::collect() {
    while (!m_spans.empty()) {
        const Span& span = m_spans.front();
        int ready = 0;
        glGetQueryObjectiv(span.queries[1], GL_QUERY_RESULT_AVAILABLE, &ready);
        if (!ready) return;
        if (span.frame != m_collecting) {
            for (int part = 0; part < kParts; ++part)
                if (m_samples[(size_t)part].size() < 256) m_samples[(size_t)part].push_back(m_sum[(size_t)part]);
            m_sum = {};
            m_collecting = span.frame;
        }
        GLuint64 from = 0, to = 0;
        glGetQueryObjectui64v(span.queries[0], GL_QUERY_RESULT, &from);
        glGetQueryObjectui64v(span.queries[1], GL_QUERY_RESULT, &to);
        m_sum[span.part] += (double)(to - from)/1e6;
        m_free.insert(m_free.end(), {span.queries[0], span.queries[1]});
        m_spans.pop_front();
    }
}

std::array<double, GpuClock::kParts> GpuClock::take_medians() {
    std::array<double, kParts> out{};
    for (int part = 0; part < kParts; ++part) {
        std::vector<double>& samples = m_samples[(size_t)part];
        if (samples.empty()) continue;
        std::nth_element(samples.begin(), samples.begin() + (std::ptrdiff_t)(samples.size()/2), samples.end());
        out[(size_t)part] = samples[samples.size()/2];
        samples.clear();
    }
    return out;
}

void GpuClock::unload() {
    for (const Span& span : m_spans) m_free.insert(m_free.end(), {span.queries[0], span.queries[1]});
    if (!m_free.empty()) glDeleteQueries((int)m_free.size(), m_free.data());
    *this = {};
}

}  // namespace terrain
