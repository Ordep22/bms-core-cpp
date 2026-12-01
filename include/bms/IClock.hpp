#pragma once

#include <cstdint>

namespace bms {

    // Fonte de tempo injetável (Req. 5 e 8).
    //
    // O core nunca chama o relógio do sistema operacional: recebe um IClock.
    // No desktop pode ser um relógio real ou o tempo da própria série CSV; nos
    // testes, o ManualClock, que o teste controla. Mesma unidade e mesmo tipo de
    // BatteryTelemetry::timestamp_ms (ms, uint32_t).
    class IClock {
    public:
        virtual ~IClock() = default;
        virtual std::uint32_t nowMs() const = 0;
    };

}  // namespace bms
