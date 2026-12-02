// FileEventWriter (Req. 5): gravação da auditoria em arquivo texto.
//
// O gravador só entrega os dados ao disco quando é destruído (ou em drain(),
// que dá flush). Por isso cada teste grava dentro de um bloco { ... } e só
// depois de fechar o bloco lê o arquivo.
#include <gtest/gtest.h>

#include "bms/FileEventWriter.hpp"
#include "bms/RingBufferEventSink.hpp"
#include "test_support_tempfile.hpp"

using bms::EventKind;
using bms::EventRecord;
using bms::FileEventWriter;
using bms::RingBufferEventSink;
using bms::SafetyEvent;
using bms::SystemState;
using testsupport::TempFile;

namespace {

EventRecord transition(std::uint32_t t, SystemState from, SystemState to) {
    EventRecord r;
    r.timestamp_ms = t;
    r.kind = EventKind::StateTransition;
    r.fromState = from;
    r.toState = to;
    return r;
}

EventRecord violation(std::uint32_t t, SafetyEvent ev, float v, float i, float temp) {
    EventRecord r;
    r.timestamp_ms = t;
    r.kind = EventKind::SafetyViolation;
    r.fromState = SystemState::Nominal;
    r.toState = SystemState::Nominal;
    r.safetyEvent = ev;
    r.voltage_v = v;
    r.current_a = i;
    r.temperature_c = temp;
    return r;
}

}  // namespace

TEST(FileEventWriter, OpenCreatesTheFileWithCommentHeader) {
    TempFile f("w_open");
    {
        FileEventWriter w(f.path());
        EXPECT_FALSE(w.isOpen());
        ASSERT_TRUE(w.open());
        EXPECT_TRUE(w.isOpen());
    }
    const auto lines = f.lines();
    ASSERT_GE(lines.size(), 2u);
    EXPECT_EQ(lines[0].substr(0, 2), "# ");
    EXPECT_EQ(lines[1].substr(0, 2), "# ");
}

TEST(FileEventWriter, OpenFailsWhenTheFolderDoesNotExist) {
    FileEventWriter w("/pasta_que_nao_existe_bms/xyz/audit.txt");
    EXPECT_FALSE(w.open());
    EXPECT_FALSE(w.isOpen());
}

TEST(FileEventWriter, WriteBeforeOpenReturnsFalse) {
    TempFile f("w_closed");
    FileEventWriter w(f.path());
    EXPECT_FALSE(w.write(transition(0, SystemState::Boot, SystemState::Nominal)));
}

TEST(FileEventWriter, WritesATransitionLineWithTimeInSeconds) {
    TempFile f("w_transition");
    {
        FileEventWriter w(f.path());
        ASSERT_TRUE(w.open());
        EXPECT_TRUE(w.write(transition(1500, SystemState::Boot, SystemState::Nominal)));
    }
    const auto lines = f.lines();
    ASSERT_FALSE(lines.empty());
    EXPECT_EQ(lines.back(), "t=1.500s | StateTransition | Boot -> Nominal | None");
}

TEST(FileEventWriter, TimeKeepsLeadingZerosInTheMilliseconds) {
    TempFile f("w_zeros");
    {
        FileEventWriter w(f.path());
        ASSERT_TRUE(w.open());
        w.write(transition(1005, SystemState::Boot, SystemState::Nominal));
    }
    EXPECT_EQ(f.lines().back().substr(0, 9), "t=1.005s ");   // 1005 ms -> 1.005, não 1.5
}

TEST(FileEventWriter, ViolationLineCarriesTheEvaluatedSample) {
    TempFile f("w_violation");
    {
        FileEventWriter w(f.path());
        ASSERT_TRUE(w.open());
        w.write(violation(1005828, SafetyEvent::OverCurrent, 3.5f, 45.0f, 25.0f));
    }
    EXPECT_EQ(f.lines().back(),
              "t=1005.828s | SafetyViolation | Nominal -> Nominal | OverCurrent | V=3.5 I=45 T=25");
}

TEST(FileEventWriter, NonViolationLinesHaveNoSampleValues) {
    TempFile f("w_nosample");
    {
        FileEventWriter w(f.path());
        ASSERT_TRUE(w.open());
        EventRecord r = transition(10, SystemState::EmergencyFailsafe, SystemState::EmergencyFailsafe);
        r.kind = EventKind::RearmRejected;
        w.write(r);
    }
    const std::string line = f.lines().back();
    EXPECT_EQ(line, "t=0.010s | RearmRejected | EmergencyFailsafe -> EmergencyFailsafe | None");
    EXPECT_EQ(line.find("V="), std::string::npos);
}

TEST(FileEventWriter, DrainWritesInOrderAndEmptiesTheBuffer) {
    TempFile f("w_drain");
    RingBufferEventSink<4> ring;
    ring.push(transition(1000, SystemState::Boot, SystemState::Nominal));
    ring.push(violation(2000, SafetyEvent::OverVoltage, 4.5f, 1.0f, 25.0f));
    ring.push(transition(2000, SystemState::Nominal, SystemState::EmergencyFailsafe));

    std::size_t written = 0;
    {
        FileEventWriter w(f.path());
        ASSERT_TRUE(w.open());
        written = w.drain(ring);
    }
    EXPECT_EQ(written, 3u);
    EXPECT_TRUE(ring.empty());

    const auto lines = f.lines();
    ASSERT_GE(lines.size(), 3u);
    const std::size_t n = lines.size();
    EXPECT_EQ(lines[n - 3].substr(0, 8), "t=1.000s");
    EXPECT_NE(lines[n - 2].find("OverVoltage"), std::string::npos);
    EXPECT_NE(lines[n - 1].find("EmergencyFailsafe"), std::string::npos);
}

TEST(FileEventWriter, DrainOnAClosedWriterWritesNothingAndKeepsTheBuffer) {
    TempFile f("w_drain_closed");
    RingBufferEventSink<4> ring;
    ring.push(transition(1, SystemState::Boot, SystemState::Nominal));

    FileEventWriter w(f.path());              // open() NÃO foi chamado
    EXPECT_EQ(w.drain(ring), 0u);
    EXPECT_EQ(ring.size(), 1u);               // nada foi perdido
}

TEST(FileEventWriter, DrainOnAnEmptyBufferReturnsZero) {
    TempFile f("w_drain_empty");
    RingBufferEventSink<4> ring;
    FileEventWriter w(f.path());
    ASSERT_TRUE(w.open());
    EXPECT_EQ(w.drain(ring), 0u);
}

TEST(FileEventWriter, NoteIsWrittenAsAComment) {
    TempFile f("w_note");
    {
        FileEventWriter w(f.path());
        ASSERT_TRUE(w.open());
        w.writeNote("fonte: data_csv/00001.csv");
    }
    EXPECT_EQ(f.lines().back(), "# fonte: data_csv/00001.csv");
}

TEST(FileEventWriter, LostSummaryAppearsOnlyWhenSomethingWasLost) {
    TempFile none("w_lost_zero");
    {
        FileEventWriter w(none.path());
        ASSERT_TRUE(w.open());
        w.writeLostSummary(0);                 // nada perdido: nada a registrar
    }
    const std::size_t baseline = none.lines().size();   // só o cabeçalho

    TempFile some("w_lost_some");
    {
        FileEventWriter w(some.path());
        ASSERT_TRUE(w.open());
        w.writeLostSummary(3);
    }
    EXPECT_EQ(some.lines().size(), baseline + 1);
    EXPECT_EQ(some.lines().back(), "# AVISO: 3 evento(s) sobrescrito(s) no buffer circular");
}

TEST(FileEventWriter, OpeningAgainStartsAFreshFile) {
    TempFile f("w_trunc");
    {
        FileEventWriter w(f.path());
        ASSERT_TRUE(w.open());
        w.writeNote("rodada antiga");
    }
    {
        FileEventWriter w(f.path());
        ASSERT_TRUE(w.open());
    }
    for (const auto& line : f.lines()) {
        EXPECT_EQ(line.find("rodada antiga"), std::string::npos);
    }
}