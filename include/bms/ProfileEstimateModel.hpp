#pragma once

#include "bms/IEstimateModel.hpp"

namespace bms {

    // Perfis do emulador: cada um fixa o "estado de saúde" da bateria simulada.
    // O emulador NÃO aprende nada: mapeia perfil + medida em indicadores
    // plausíveis, para exercitar a interface do Req. 4 antes de existir um
    // modelo real (etapa 2 da dissertação).
    enum class EstimateProfile : std::uint8_t {
        Healthy,    // bateria nova
        Aged,       // meia-vida
        EndOfLife   // fim de vida
    };

    class ProfileEstimateModel final : public IEstimateModel {
    public:
        explicit ProfileEstimateModel(EstimateProfile profile = EstimateProfile::Healthy,
                                      float vMin = 2.8f,
                                      float vMax = 4.2f);

        void     estimate(const FeatureVector& features,
                          std::uint32_t timestamp_ms) override;
        Estimate lastEstimate() const override;

        void setProfile(EstimateProfile profile);

    private:
        // Interpola a tensão entre vMin_ e vMax_ e limita o resultado a 0..100.
        float socFromVoltage(float voltage_v) const;

        EstimateProfile profile_;
        float           vMin_;
        float           vMax_;
        Estimate        last_{};   // começa com valid = false
    };

}  // namespace bms
