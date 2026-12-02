// CoreController (Req. 3 e 5): auditoria e prazo, com sink e relógio injetados.
//   - toda troca de estado vira StateTransition
//   - violação tratada vira SafetyViolation ANTES da transição
//   - em Failsafe (retentivo) violações não são registradas (P7)
//   - rearme: RearmRejected / RearmAccepted (+ transição Failsafe -> Boot)
//   - prazo entre ticks: DeadlineViolation (stub, P6)

#include <gtest/gtest.h>

#include <vector>

#include "bms/CoreController.hpp"
#include "bms/ProfileEstimateModel.hpp"
#include "bms/ManualClock.hpp"
#include "bms/RingBufferEventSink.hpp"

using bms::BatteryTelemetry;
using bms::CoreController;
using bms::ProfileEstimateModel;
using bms::EventKind;
using bms::EventRecord;
using bms::ManualClock;
using bms::RingBufferEventSink;
using bms::SafetyEvent;
using bms::SystemState;

namespace {

BatteryTelemetry nominalSample(std::uint32_t t) {
    BatteryTelemetry s;
    s.timestamp_ms = t;
    s.voltage_v = 3.7f;
    s.current_a = 1.0f;
    s.temperature_c = 25.0f;
    return s;
}

BatteryTelemetry overCurrentSample(std::uint32_t t) {
    BatteryTelemetry s = nominalSample(t);
    s.current_a = 45.0f;
    return s;
}

std::vector<EventRecord> drain(RingBufferEventSink<16>& ring) {
    std::vector<EventRecord> all;
    EventRecord r;
    while (ring.pop(r)) {
        all.push_back(r);
    }
    return all;
}

struct Fixture : ::testing::Test {
    RingBufferEventSink<16> ring;
    ManualClock clock;
    ProfileEstimateModel model;
};

}  // namespace

TEST_F(Fixture, FirstNominalSampleLogsBootToNominal) {
    CoreController c(ring, clock, model);
    c.start();
    clock.set(100);
    c.tick(nominalSample(100));

    const auto ev = drain(ring);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].kind, EventKind::StateTransition);
    EXPECT_EQ(ev[0].fromState, SystemState::Boot);
    EXPECT_EQ(ev[0].toState, SystemState::Nominal);
    EXPECT_EQ(ev[0].timestamp_ms, 100u);
}

TEST_F(Fixture, ViolationLogsViolationThenTransition) {
    CoreController c(ring, clock, model);
    c.start();
    c.tick(nominalSample(0));
    clock.set(500);
    c.tick(overCurrentSample(500));

    const auto ev = drain(ring);
    ASSERT_EQ(ev.size(), 3u);  // Boot->Nominal, violação, Nominal->Failsafe
    EXPECT_EQ(ev[1].kind, EventKind::SafetyViolation);
    EXPECT_EQ(ev[1].safetyEvent, SafetyEvent::OverCurrent);
    EXPECT_EQ(ev[1].fromState, SystemState::Nominal);
    EXPECT_EQ(ev[2].kind, EventKind::StateTransition);
    EXPECT_EQ(ev[2].fromState, SystemState::Nominal);
    EXPECT_EQ(ev[2].toState, SystemState::EmergencyFailsafe);
    EXPECT_EQ(ev[2].timestamp_ms, 500u);
    EXPECT_EQ(c.state(), SystemState::EmergencyFailsafe);
}

TEST_F(Fixture, ViolationRecordCarriesTheEvaluatedSample) {
    CoreController c(ring, clock, model);
    c.start();
    c.tick(nominalSample(0));
    BatteryTelemetry s = overCurrentSample(500);
    s.voltage_v = 3.9f;
    s.temperature_c = 31.5f;
    clock.set(500);
    c.tick(s);

    const auto ev = drain(ring);
    ASSERT_EQ(ev.size(), 3u);
    EXPECT_FLOAT_EQ(ev[1].voltage_v, 3.9f);
    EXPECT_FLOAT_EQ(ev[1].current_a, 45.0f);
    EXPECT_FLOAT_EQ(ev[1].temperature_c, 31.5f);
    EXPECT_FLOAT_EQ(ev[2].current_a, 0.0f);  // transição não carrega amostra
}

TEST_F(Fixture, FailsafeIgnoresAndDoesNotLogFurtherViolations) {
    CoreController c(ring, clock, model);
    c.start();
    c.tick(nominalSample(0));
    c.tick(overCurrentSample(10));
    const std::size_t before = ring.size();

    c.tick(overCurrentSample(20));
    c.dispatch(SafetyEvent::OverVoltage);

    EXPECT_EQ(ring.size(), before);
    EXPECT_EQ(c.state(), SystemState::EmergencyFailsafe);
}

TEST_F(Fixture, RearmRejectedIsLogged) {
    CoreController c(ring, clock, model);
    c.start();
    EXPECT_FALSE(c.requestRearm());  // em Boot

    const auto ev = drain(ring);
    ASSERT_EQ(ev.size(), 1u);
    EXPECT_EQ(ev[0].kind, EventKind::RearmRejected);
    EXPECT_EQ(ev[0].fromState, SystemState::Boot);
}

TEST_F(Fixture, RearmAcceptedLogsRearmThenTransitionToBoot) {
    CoreController c(ring, clock, model);
    c.start();
    c.tick(nominalSample(0));
    c.tick(overCurrentSample(10));
    drain(ring);

    EXPECT_FALSE(c.requestRearm());  // caracterização desligada
    c.setCharacterizationMode(true);
    EXPECT_TRUE(c.requestRearm());

    const auto ev = drain(ring);
    ASSERT_EQ(ev.size(), 3u);
    EXPECT_EQ(ev[0].kind, EventKind::RearmRejected);
    EXPECT_EQ(ev[1].kind, EventKind::RearmAccepted);
    EXPECT_EQ(ev[2].kind, EventKind::StateTransition);
    EXPECT_EQ(ev[2].fromState, SystemState::EmergencyFailsafe);
    EXPECT_EQ(ev[2].toState, SystemState::Boot);
    EXPECT_EQ(c.state(), SystemState::Boot);
}

TEST_F(Fixture, LateTickLogsDeadlineViolationAndGoesToFailsafe) {
    CoreController c(ring, clock, model, 100);
    c.start();
    clock.set(0);
    c.tick(nominalSample(0));
    clock.set(50);
    c.tick(nominalSample(50));  // dentro do prazo
    EXPECT_EQ(c.state(), SystemState::Nominal);

    clock.set(300);             // 250 ms desde o último tick
    c.tick(nominalSample(300));

    const auto ev = drain(ring);
    ASSERT_EQ(ev.size(), 3u);   // Boot->Nominal, DeadlineViolation, ->Failsafe
    EXPECT_EQ(ev[1].kind, EventKind::SafetyViolation);
    EXPECT_EQ(ev[1].safetyEvent, SafetyEvent::DeadlineViolation);
    EXPECT_EQ(c.state(), SystemState::EmergencyFailsafe);
}

TEST_F(Fixture, DeadlineExactlyAtLimitIsAllowed) {
    CoreController c(ring, clock, model, 100);
    c.start();
    clock.set(0);
    c.tick(nominalSample(0));
    clock.set(100);  // exatamente o prazo (mesma regra do D2: só acima viola)
    c.tick(nominalSample(100));
    EXPECT_EQ(c.state(), SystemState::Nominal);
}

TEST_F(Fixture, DeadlineDisabledWhenZero) {
    CoreController c(ring, clock, model, 0);
    c.start();
    clock.set(0);
    c.tick(nominalSample(0));
    clock.set(1000000);
    c.tick(nominalSample(1000000));
    EXPECT_EQ(c.state(), SystemState::Nominal);
}

TEST_F(Fixture, ClockGoingBackwardsIsNotADeadlineViolation) {
    CoreController c(ring, clock, model, 100);
    c.start();
    clock.set(5000);
    c.tick(nominalSample(5000));
    clock.set(10);   // volta do contador de 32 bits
    c.tick(nominalSample(10));
    EXPECT_EQ(c.state(), SystemState::Nominal);
}
