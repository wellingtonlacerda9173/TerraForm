#include "terrain/workers.h"

namespace terrain {

std::unique_ptr<Result> build(const Request& request) {
    auto result = std::make_unique<Result>();
    result->block = request.block;
    result->version = request.version;
    build_maps(*request.region, result->maps);
    result->far_ground = build_far_ground(*request.region);
    result->has_detail = request.detail;
    result->lava = find_lava(*request.region);
    if (request.detail) {
        result->fine_ground = build_fine_ground(*request.region);
        result->water = build_water(*request.region);
        result->outcrops = build_outcrops(*request.region);
        result->stones = build_stones(*request.region);
        result->plants = build_plants(*request.region, result->fine_ground, request.keep_clear, request.wild);
    }
    return result;
}

Workers::Workers(int threads) {
    for (int i = 0; i < threads; ++i) m_threads.emplace_back([this] { run(); });
}

Workers::~Workers() {
    {
        std::lock_guard lock(m_mutex);
        m_stopping = true;
        m_requests.clear();
    }
    m_has_request.notify_all();
    for (std::thread& thread : m_threads) thread.join();
}

void Workers::run() {
    std::unique_lock lock(m_mutex);
    for (;;) {
        m_has_request.wait(lock, [this] { return m_stopping || !m_requests.empty(); });
        if (m_stopping) return;
        Pending pending = std::move(m_requests.front());
        m_requests.pop_front();
        lock.unlock();
        std::unique_ptr<Result> result = build(pending.request);
        lock.lock();
        if (pending.epoch != m_epoch) continue;     // descartado enquanto era montado
        m_results.push_back({std::move(result), pending.epoch});
        m_has_result.notify_one();
    }
}

void Workers::submit(Request request) {
    {
        std::lock_guard lock(m_mutex);
        m_requests.push_back({std::move(request), m_epoch});
    }
    ++m_in_flight;
    m_has_request.notify_one();
}

std::unique_ptr<Result> Workers::collect(std::unique_lock<std::mutex>&) {
    if (m_results.empty()) return nullptr;
    std::unique_ptr<Result> result = std::move(m_results.front().result);
    m_results.pop_front();
    --m_in_flight;
    return result;
}

std::unique_ptr<Result> Workers::take() {
    std::unique_lock lock(m_mutex);
    return collect(lock);
}

std::unique_ptr<Result> Workers::wait() {
    if (m_in_flight == 0) return nullptr;
    std::unique_lock lock(m_mutex);
    m_has_result.wait(lock, [this] { return !m_results.empty(); });
    return collect(lock);
}

void Workers::discard() {
    std::lock_guard lock(m_mutex);
    ++m_epoch;
    m_requests.clear();
    m_results.clear();
    m_in_flight = 0;
}

}  // namespace terrain
