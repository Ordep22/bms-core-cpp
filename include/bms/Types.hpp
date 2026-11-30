#pragma once

// Types.hpp fica LEVE de propósito: só <cstdint>.
// <fstream>, <string>, <memory> e <optional> NÃO entram aqui: este header é
// incluído por TODO o core, e o Req. 7 proíbe std::string / iostream no core.
// (Arquivo e string são da camada platform_desktop.)
#include <cstdint>

namespace bms {

    // Modos de operação do sistema
    enum class SystemState : uint8_t {
        Boot = 0,
        Nominal,
        EmergencyFailsafe
    };

    // Flags de falha para auditoria
    enum class FaultCode : uint16_t {
        None = 0x0000,
        OverVoltage = 0x0001,
        UnderVoltage = 0x0002,
        OverCurrent = 0x0004,
        OverTemperature = 0x0008,
        CommunicationLoss = 0x0010,
        SensorFault = 0x0020
    };

    enum class SafetyEvent {
        None,
        OverVoltage,
        UnderVoltage,
        OverCurrent,
        ThermalRunaway,
        DeadlineViolation
    };

    // Estrutura de telemetria estática (pronta para RTOS)
    struct BatteryTelemetry {
        uint32_t timestamp_ms{0};
        float voltage_v{0.0f};
        float current_a{0.0f};
        float temperature_c{0.0f};
        float soc_percentage{0.0f};
        float soh_percentage{0.0f};
        float rul_cycles{0.0f};
    };

    // Regra: UM campo por condição usada no SafetyMonitor::evaluate().
    struct SafetyThresholds {
        float max_voltage_v{4.2f};        // sobretensão:   V > max_voltage_v
        float min_voltage_v{2.8f};        // subtensão:     V < min_voltage_v
        float max_current_a{30.0f};       // sobrecorrente: |I| > max_current_a (D1)
        float max_temperature_c{60.0f};   // Tmax do detector térmico
        float max_dtemp_c_per_s{1.0f};    // θ crítico, em °C/s
        // TODO: valor PROVISÓRIO. Trocar pelo θ do CONOPS (2.7.1).
    };

    // Perfis sintéticos de anomalia (Req. 1): degrau de temperatura, rampa
    // de dT/dt, violação de tensão e violação de corrente. Cada perfil liga
    // e desliga de forma independente.
    //
    // Unidades: instantes em ms (uint32_t), a MESMA unidade e o MESMO tipo de
    // BatteryTelemetry::timestamp_ms. Comparar instante com instante é exato,
    // sem conversão e sem arredondamento de float nas bordas das janelas.
    // Valores em float, como a telemetria.
    struct AnomalyProfileConfig {
        // Degrau de temperatura a partir de temp_step_start_ms
        bool     enable_temp_step{false};
        uint32_t temp_step_start_ms{0};
        float    temp_step_delta_c{0.0f};

        // Rampa contínua de dT/dt a partir de ramp_start_ms
        bool     enable_dt_ramp{false};
        uint32_t ramp_start_ms{0};
        float    ramp_rate_c_per_s{0.0f};

        // Violação de tensão na janela [v_viol_start_ms, v_viol_end_ms]
        bool     enable_voltage_violation{false};
        uint32_t v_viol_start_ms{0};
        uint32_t v_viol_end_ms{0};
        float    forced_voltage_v{0.0f};

        // Violação de corrente na janela [i_viol_start_ms, i_viol_end_ms]
        bool     enable_current_violation{false};
        uint32_t i_viol_start_ms{0};
        uint32_t i_viol_end_ms{0};
        float    forced_current_a{0.0f};
    };

}  // namespace bms
