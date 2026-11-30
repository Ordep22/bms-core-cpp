#pragma once

#include <cstdint>
#include "bms/Types.hpp"

namespace bms {

    enum class DataStatus : std::uint8_t {Ok, EndOfData, Error};

    class IDataSource {
    public:
        virtual ~IDataSource() = default;
        virtual DataStatus read(BatteryTelemetry& out) = 0;
        virtual void reset() = 0;
    };
}
