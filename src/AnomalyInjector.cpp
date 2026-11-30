#include "bms/AnomalyInjector.hpp"

namespace bms {
    // [1] Membro de REFERÊNCIA só pode ser ligado na lista de inicialização
    AnomalyInjector::AnomalyInjector(IDataSource& inner, const AnomalyProfileConfig& config)
    : inner_(inner), config_(config) {}

    DataStatus AnomalyInjector::read(BatteryTelemetry &out) {

        DataStatus status = inner_.read(out);

        if (status != DataStatus::Ok) {
            return status;
        }
        applyAnomalies(out);
        previousTimestamp_ms_ = out.timestamp_ms;
        hasPrevious_ = true;
        return DataStatus::Ok;
    }

    void AnomalyInjector::reset() {

        inner_.reset();
        hasPrevious_ = false;
        previousTimestamp_ms_ = 0;
        accumulatedRamp_c_ = 0.0f;
    }

    void AnomalyInjector::applyAnomalies(BatteryTelemetry& sample) {

        const uint32_t t = sample.timestamp_ms;

        // ---- PERFIL 1: TENSÃO FORÇADA
        if ((config_.enable_voltage_violation) && (config_.v_viol_start_ms <=  t) && (t <= config_.v_viol_end_ms)) {

            sample.voltage_v = config_.forced_voltage_v;

        }else {
            //Do nothing
        }

        // ---- PERFIL 2: CORRENTE FORÇADA
        if ((config_.enable_current_violation) && (config_.i_viol_start_ms <= t) && (t <= config_.i_viol_end_ms)) {

            sample.current_a = config_.forced_current_a;

        }else {
            //Do nothing
        }

        // ---- PERFIL 3: DEGRAU DE TEMPERATURA -------------------------------

        if ((config_.enable_temp_step) && (t >= config_.temp_step_start_ms)) {
            sample.temperature_c += config_.temp_step_delta_c;
        }
        else {
            //Do nothing
        }

        // ---- PERFIL 4: RAMPA DE dT/dt (por último; precisa de memória) -----
        if ((config_.enable_dt_ramp)&&(t >= config_.ramp_start_ms)) {
            if ((hasPrevious_)&&(t > previousTimestamp_ms_)) {
                const float delta_t = static_cast<float>(t - previousTimestamp_ms_) / 1000.0f;
                accumulatedRamp_c_ += config_.ramp_rate_c_per_s*delta_t;
            }else {
                //Do nothing
            }
            sample.temperature_c += accumulatedRamp_c_;
        }else {
            //Do nothing
        }

    }
}





