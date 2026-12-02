#include "bms/ProfileEstimateModel.hpp"

#include <algorithm>

namespace bms {

ProfileEstimateModel::ProfileEstimateModel(EstimateProfile profile, float vMin, float vMax)
    : profile_(profile), vMin_(vMin), vMax_(vMax) {}

void ProfileEstimateModel::setProfile(EstimateProfile profile) {
    profile_ = profile;
}

Estimate ProfileEstimateModel::lastEstimate() const {
    return last_;   // cópia de uma struct pequena: custo constante, sem bloqueio
}

// ---------------------------------------------------------------------
// [1] socFromVoltage(): SoC linear entre vMin_ e vMax_
// ---------------------------------------------------------------------
float ProfileEstimateModel::socFromVoltage(float voltage_v) const {
    // Se vMax_ <= vMin_, a faixa é inválida ou degenerada; evita divisão por zero
    // devolvendo 0.0f de forma segura.
    const float span = vMax_ - vMin_;
    if (span <= 0.0f) {
        return 0.0f;
    }

    float fracao = (voltage_v - vMin_) / span;
    fracao = std::clamp(fracao, 0.0f, 1.0f);
    return fracao * 100.0f;
}

// ---------------------------------------------------------------------
// [2] estimate(): preenche last_ conforme o perfil
// ---------------------------------------------------------------------
void ProfileEstimateModel::estimate(const FeatureVector& features,
                                    std::uint32_t timestamp_ms) {
    // PASSO 1. Validade. A estimativa é inválida se a tensão for <= 0
    //          (sensor em curto ou leitura perdida). Nesse caso:
    //            last_.valid = false;  last_.timestamp_ms = timestamp_ms;
    //            return;
    //          (mantenha os números antigos; só a bandeira muda.)
    const float voltage_v = features[kFeatureVoltage];
    if (voltage_v <= 0.0f) {
        last_.valid = false;
        last_.timestamp_ms = timestamp_ms;
        return;
    }

    // PASSO 2. SoC: socFromVoltage(features[kFeatureVoltage]).
    last_.soc_percentage = socFromVoltage(voltage_v);

    // PASSO 3. SoH e RUL fixos por perfil (use um switch sobre profile_):
    //            Healthy   -> SoH 100, RUL 1000
    //            Aged      -> SoH  85, RUL  400
    //            EndOfLife -> SoH  70, RUL   50
    //          Esses números são do emulador, não de um modelo: registre isso
    //          no relatório como premissa.
    switch (profile_) {
        case EstimateProfile::Healthy:
            last_.soh_percentage = 100.0f;
            last_.rul_cycles     = 1000.0f;
            break;
        case EstimateProfile::Aged:
            last_.soh_percentage = 85.0f;
            last_.rul_cycles     = 400.0f;
            break;
        case EstimateProfile::EndOfLife:
            last_.soh_percentage = 70.0f;
            last_.rul_cycles     = 50.0f;
            break;
    }

    // PASSO 4. last_.valid = true; last_.timestamp_ms = timestamp_ms;
    last_.valid = true;
    last_.timestamp_ms = timestamp_ms;
}

}  // namespace bms