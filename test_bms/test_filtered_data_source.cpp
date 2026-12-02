// FilteredDataSource (Req. 1): decorador de média móvel.
#include <gtest/gtest.h>

#include <array>
#include <cstddef>

#include "bms/FilteredDataSource.hpp"

using bms::BatteryTelemetry;
using bms::DataStatus;
using bms::FilteredDataSource;

namespace {

// Fonte falsa: entrega as amostras que o teste escolheu e depois EndOfData.
template <std::size_t K>
class FakeSource final : public bms::IDataSource {
public:
    explicit FakeSource(const std::array<BatteryTelemetry, K>& samples) : samples_(samples) {}
    DataStatus read(BatteryTelemetry& out) override {
        if (next_ >= K) { return DataStatus::EndOfData; }
        out = samples_[next_++];
        return DataStatus::Ok;
    }
    void reset() override { next_ = 0; }
private:
    std::array<BatteryTelemetry, K> samples_;
    std::size_t next_{0};
};

BatteryTelemetry sample(std::uint32_t t, float v, float i, float temp) {
    BatteryTelemetry s{};
    s.timestamp_ms = t;
    s.voltage_v = v;
    s.current_a = i;
    s.temperature_c = temp;
    return s;
}

constexpr float kTol = 0.001f;

}  // namespace

TEST(FilteredDataSource, AveragesVoltageCurrentAndTemperature) {
    FakeSource<2> src({sample(0, 4.0f, 1.0f, 20.0f), sample(1000, 3.0f, 3.0f, 30.0f)});
    FilteredDataSource<2> filtered(src);
    BatteryTelemetry out{};

    ASSERT_EQ(filtered.read(out), DataStatus::Ok);
    EXPECT_NEAR(out.voltage_v, 4.0f, kTol);          // janela parcial: só 1 amostra

    ASSERT_EQ(filtered.read(out), DataStatus::Ok);
    EXPECT_NEAR(out.voltage_v, 3.5f, kTol);
    EXPECT_NEAR(out.current_a, 2.0f, kTol);
    EXPECT_NEAR(out.temperature_c, 25.0f, kTol);
}

TEST(FilteredDataSource, KeepsTimestampOfTheRawSample) {
    FakeSource<2> src({sample(1000, 4.0f, 1.0f, 20.0f), sample(2500, 3.0f, 1.0f, 20.0f)});
    FilteredDataSource<2> filtered(src);
    BatteryTelemetry out{};

    ASSERT_EQ(filtered.read(out), DataStatus::Ok);
    EXPECT_EQ(out.timestamp_ms, 1000u);
    ASSERT_EQ(filtered.read(out), DataStatus::Ok);
    EXPECT_EQ(out.timestamp_ms, 2500u);
}

TEST(FilteredDataSource, EndOfDataIsForwardedAndOutputUntouched) {
    FakeSource<1> src({sample(0, 4.0f, 1.0f, 20.0f)});
    FilteredDataSource<2> filtered(src);
    BatteryTelemetry out{};

    ASSERT_EQ(filtered.read(out), DataStatus::Ok);
    out.voltage_v = 9.0f;
    EXPECT_EQ(filtered.read(out), DataStatus::EndOfData);
    EXPECT_NEAR(out.voltage_v, 9.0f, kTol);
}

TEST(FilteredDataSource, ResetClearsTheWindow) {
    FakeSource<2> src({sample(0, 4.0f, 1.0f, 20.0f), sample(1000, 2.0f, 1.0f, 20.0f)});
    FilteredDataSource<2> filtered(src);
    BatteryTelemetry out{};

    ASSERT_EQ(filtered.read(out), DataStatus::Ok);
    ASSERT_EQ(filtered.read(out), DataStatus::Ok);
    filtered.reset();

    ASSERT_EQ(filtered.read(out), DataStatus::Ok);
    EXPECT_NEAR(out.voltage_v, 4.0f, kTol);          // sem herdar o 2.0 da rodada anterior
}