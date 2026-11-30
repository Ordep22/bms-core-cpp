#pragma once
#include "bms/Types.hpp"
#include "bms/IDataSource.hpp"

namespace bms {
    class AnomalyInjector final : public IDataSource {
    public:
        AnomalyInjector(IDataSource& inner, const AnomalyProfileConfig& config);
        DataStatus read(BatteryTelemetry& out) override;
        void reset() override;

    private:
        IDataSource& inner_;
        AnomalyProfileConfig config_;
        bool hasPrevious_{false};
        uint32_t previousTimestamp_ms_{0};
        float accumulatedRamp_c_{0.0f};
        void applyAnomalies(BatteryTelemetry& out);
    };
}

