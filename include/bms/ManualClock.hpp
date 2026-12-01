#pragma once

#include "bms/IClock.hpp"

namespace bms {

    // Relógio controlado por quem o usa: só avança com set() ou advance().
    // Serve aos testes e à reprodução de séries gravadas (o instante vem do
    // próprio dado). Sem dependência de sistema operacional: pode ficar no core.
    class ManualClock final : public IClock {
    public:
        explicit ManualClock(std::uint32_t startMs = 0) : nowMs_(startMs) {}

        std::uint32_t nowMs() const override { return nowMs_; }

        void set(std::uint32_t ms) { nowMs_ = ms; }
        void advance(std::uint32_t deltaMs) { nowMs_ += deltaMs; }

    private:
        std::uint32_t nowMs_;
    };

}  // namespace bms
