#pragma once

#include <array>
#include <cstddef>
#include <cstdint>

namespace bms {

    // ---------------------------------------------------------------------
    // Req. 4: indicadores preditivos (SoC, SoH, RUL).
    //
    // Tudo aqui tem tamanho FIXO e vive na pilha ou dentro dos objetos:
    // sem std::vector, sem new (Req. 7 e 8).
    // ---------------------------------------------------------------------

    // Vetor de características de entrada do modelo (tamanho fixo).
    // Ordem das posições (contrato entre quem monta o vetor e o modelo):
    //   [0] tensão (V)   [1] corrente (A)   [2] temperatura (°C)
    constexpr std::size_t kFeatureCount = 3;
    using FeatureVector = std::array<float, kFeatureCount>;

    enum FeatureIndex : std::size_t {
        kFeatureVoltage     = 0,
        kFeatureCurrent     = 1,
        kFeatureTemperature = 2
    };

    // Resultado de uma estimativa. Estrutura simples, copiável em tempo constante.
    struct Estimate {
        float         soc_percentage{0.0f};  // 0..100
        float         soh_percentage{0.0f};  // 0..100
        float         rul_cycles{0.0f};      // ciclos restantes (>= 0)
        bool          valid{false};          // false = NÃO usar os números acima
        std::uint32_t timestamp_ms{0};       // instante em que foi calculada
    };

    // Interface do modelo de estimativa (injetada por referência, Req. 9).
    //
    // Duas operações, de propósito separadas:
    //   estimate()     : calcula e ARMAZENA. Pode ser mais cara.
    //   lastEstimate() : só lê o último resultado. Custo constante, não bloqueia,
    //                    não calcula (é o que o ciclo de supervisão e a CLI usam).
    class IEstimateModel {
    public:
        virtual ~IEstimateModel() = default;

        virtual void estimate(const FeatureVector& features,
                              std::uint32_t timestamp_ms) = 0;

        virtual Estimate lastEstimate() const = 0;
    };

}  // namespace bms
