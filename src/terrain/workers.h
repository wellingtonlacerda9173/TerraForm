#pragma once

#include "terrain/block.h"
#include "terrain/plants.h"
#include "terrain/rocks.h"

#include <condition_variable>
#include <deque>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

// Threads que montam blocos. Recebem uma cópia das colunas e devolvem dados: nem mundo vivo, nem OpenGL.
namespace terrain {

struct Request {
    int block = 0;
    uint32_t version = 0;           // do bloco, quando a cópia foi tirada
    bool detail = false;            // também a malha de perto
    std::unique_ptr<Region> region;
    bool wild = false;              // o planeta já tem vegetação
    std::vector<KeepClear> keep_clear;
};

struct Result {
    int block = 0;
    uint32_t version = 0;
    Maps maps;
    Ground far_ground;
    std::vector<LavaPoint> lava;
    bool has_detail = false;
    Ground fine_ground;
    std::vector<GroundVertex> water;    // daqui para baixo, só com detalhe
    Outcrops outcrops;
    std::vector<Stone> stones;
    Plants plants;
};

std::unique_ptr<Result> build(const Request& request);

class Workers {
public:
    explicit Workers(int threads);
    ~Workers();
    Workers(const Workers&) = delete;
    Workers& operator=(const Workers&) = delete;

    void submit(Request request);
    std::unique_ptr<Result> take();             // vazio: nada pronto
    std::unique_ptr<Result> wait();             // espera o próximo; vazio: nada em andamento
    int in_flight() const { return m_in_flight; }   // pedidos cujo resultado ainda não foi recolhido
    void discard();                             // esquece tudo o que foi pedido até aqui

private:
    void run();
    std::unique_ptr<Result> collect(std::unique_lock<std::mutex>& lock);

    struct Pending { Request request; unsigned epoch; };
    struct Done { std::unique_ptr<Result> result; unsigned epoch; };
    std::mutex m_mutex;
    std::condition_variable m_has_request, m_has_result;
    std::deque<Pending> m_requests;
    std::deque<Done> m_results;
    unsigned m_epoch = 0;
    int m_in_flight = 0;                        // só a thread principal mexe
    bool m_stopping = false;
    std::vector<std::thread> m_threads;
};

}  // namespace terrain
