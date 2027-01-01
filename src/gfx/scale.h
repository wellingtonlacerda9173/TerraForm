#pragma once

namespace gfx {

// Resolução da cena que cabe no tempo de placa: desce logo que estoura, sobe só quando sobra folga por
// alguns segundos. Só contas: quem mede e quem troca os alvos é gfx.cpp.
class DynamicScale {
public:
    static constexpr float kMin = 0.60f, kStep = 0.05f;

    // Um quadro medido na placa, em milissegundos. Verdadeiro = a escala mudou.
    bool add(float gpu_ms, float budget_ms, float max_scale);
    float scale(float max_scale) const;

private:
    static constexpr int kWindow = 24;      // quadros por decisão
    static constexpr int kSettle = 6;       // depois de uma troca ainda chegam medidas do tamanho antigo
    static constexpr int kCalm = 5;         // decisões folgadas seguidas antes de subir

    float m_scale = 1.0f;
    float m_samples[kWindow] = {};
    int m_count = -kSettle;                 // negativo = medidas a ignorar
    int m_calm = 0;
};

}  // namespace gfx
