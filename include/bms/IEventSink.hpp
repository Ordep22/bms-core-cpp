#pragma once

#include <cstdint>
#include "bms/Types.hpp"


namespace bms {

    enum class EventKind : std::uint8_t {
        StateTransition,
        SafetyViolation,
        RearmAccepted,
        RearmRejected,
    };

    // Registro de auditoria: tamanho fixo, sem ponteiros nem std::string,
    // para caber num buffer circular sem alocação (Req. 5 e 8).
    //   StateTransition : fromState -> toState
    //   SafetyViolation : estado em que o evento chegou (from == to), o
    //                     SafetyEvent em safetyEvent e os valores da amostra
    //                     avaliada (voltage_v, current_a, temperature_c), para
    //                     conferir o evento contra o dado de entrada
    //   RearmAccepted   : Failsafe -> Boot
    //   RearmRejected   : estado atual (from == to)
    struct EventRecord {
        std::uint32_t timestamp_ms{0};
        EventKind kind{EventKind::StateTransition};
        SystemState fromState{SystemState::Boot};
        SystemState toState{SystemState::Boot};
        SafetyEvent safetyEvent{SafetyEvent::None};
        float voltage_v{0.0f};       // só preenchidos em SafetyViolation
        float current_a{0.0f};
        float temperature_c{0.0f};
    };

    class IEventSink {
    public:
        virtual ~IEventSink() = default;
        virtual bool push(const EventRecord& record) = 0;
    };

}