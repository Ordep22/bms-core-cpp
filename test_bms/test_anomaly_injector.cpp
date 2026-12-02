// test_bms/test_anomaly_injector.cpp
// =====================================================================
// AnomalyInjector   (Req. 1: injeção de perfis sintéticos de anomalia)
// ---------------------------------------------------------------------
// O QUE É
//   Decorador de IDataSource. Pede a amostra à fonte interna e altera os
//   campos conforme os perfis ligados (degrau, rampa, tensão, corrente).
//
// POR QUE É ASSIM
//   As bases NASA/CALCE não têm fuga térmica. O injetor fabrica o evento
//   de forma REPRODUTÍVEL (sem aleatoriedade) para o monitor detectar.
//
// CONTRATO TESTADO
//   - Todos os perfis desligados .............. a amostra passa inalterada
//   - Fonte interna acabou .................... EndOfData propagado
//   - Degrau: antes do início ................. inalterada
//   - Degrau: no início e depois .............. temperatura + delta
//   - Rampa .................................. acréscimo = taxa x tempo
//                                              (ex.: 5 °C/s por 2 s = +10 °C)
//   - Tensão forçada: dentro da janela ........ voltage_v = forced_voltage_v
//   - Tensão forçada: fora da janela .......... inalterada
//   - Bordas da janela (início e fim) ......... incluídas
//   - reset() ................................ a rampa recomeça do zero
//   - Integração: rampa acima do θ e T > Tmax . SafetyMonitor devolve
//                                              ThermalRunaway
// =====================================================================

#include <gtest/gtest.h>

#include <cstddef>
#include <utility>
#include <vector>

#include "bms/AnomalyInjector.hpp"
#include "bms/SafetyMonitor.hpp"

using bms::AnomalyInjector;
using bms::AnomalyProfileConfig;
using bms::BatteryTelemetry;
using bms::DataStatus;
using bms::IDataSource;
using bms::SafetyEvent;
using bms::SafetyMonitor;

namespace {

// DUBLÊ DE TESTE: uma fonte falsa que entrega amostras que VOCÊ escolhe.
// Guarda um std::vector de BatteryTelemetry e um índice. read() devolve a
// próxima; ao acabar devolve EndOfData. reset() volta o índice a zero.
// (Em teste vale usar std::vector; o Req. 7 vale só para o core.)
class FakeSource : public IDataSource {
public:
    explicit FakeSource(std::vector<BatteryTelemetry> samples)
        : samples_(std::move(samples)) {}

    DataStatus read(BatteryTelemetry& out) override {
        if (index_ >= samples_.size()) {
            return DataStatus::EndOfData;
        }
        out = samples_[index_];
        ++index_;
        return DataStatus::Ok;
    }

    void reset() override { index_ = 0; }

private:
    std::vector<BatteryTelemetry> samples_;
    std::size_t index_{0};
};

// Monta uma amostra, para os testes não repetirem seis linhas de preenchimento.
BatteryTelemetry makeSample(uint32_t ms, float v, float i, float t) {
    BatteryTelemetry sample;
    sample.timestamp_ms  = ms;
    sample.voltage_v     = v;
    sample.current_a     = i;
    sample.temperature_c = t;
    return sample;
}

}  // namespace

// ---------------------------------------------------------------------
// Todos os perfis desligados: a amostra passa inalterada
// ---------------------------------------------------------------------
TEST(AnomalyInjector, SemPerfisAAmostraPassaInalterada) {
    FakeSource fonte({makeSample(1000, 3.7f, -1.0f, 25.0f)});
    const AnomalyProfileConfig config;  // tudo desligado
    AnomalyInjector injetor(fonte, config);

    BatteryTelemetry saida;
    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);

    EXPECT_EQ(saida.timestamp_ms, 1000u);
    EXPECT_FLOAT_EQ(saida.voltage_v, 3.7f);
    EXPECT_FLOAT_EQ(saida.current_a, -1.0f);
    EXPECT_FLOAT_EQ(saida.temperature_c, 25.0f);
}

// Fonte interna acabou: EndOfData propagado
TEST(AnomalyInjector, FonteInternaAcabouPropagaEndOfData) {
    FakeSource fonte({makeSample(0, 3.7f, -1.0f, 25.0f)});
    AnomalyInjector injetor(fonte, AnomalyProfileConfig{});

    BatteryTelemetry saida;
    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_EQ(injetor.read(saida), DataStatus::EndOfData);
}

// Degrau: antes do início, a amostra fica inalterada
TEST(AnomalyInjector, DegrauAntesDoInicioNaoAlteraAAmostra) {
    FakeSource fonte({makeSample(999, 3.7f, -1.0f, 25.0f)});
    AnomalyProfileConfig config;
    config.enable_temp_step   = true;
    config.temp_step_start_ms = 1000;
    config.temp_step_delta_c  = 30.0f;
    AnomalyInjector injetor(fonte, config);

    BatteryTelemetry saida;
    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.temperature_c, 25.0f);
}

// Degrau: no início e depois, temperatura + delta
TEST(AnomalyInjector, DegrauNoInicioEDepoisSomaODelta) {
    FakeSource fonte({makeSample(1000, 3.7f, -1.0f, 25.0f),
                      makeSample(2000, 3.7f, -1.0f, 26.0f)});
    AnomalyProfileConfig config;
    config.enable_temp_step   = true;
    config.temp_step_start_ms = 1000;
    config.temp_step_delta_c  = 30.0f;
    AnomalyInjector injetor(fonte, config);

    BatteryTelemetry saida;
    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.temperature_c, 55.0f);   // exatamente no início: já vale

    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.temperature_c, 56.0f);   // depois: segue somando
    // Os outros canais não mudam
    EXPECT_FLOAT_EQ(saida.voltage_v, 3.7f);
    EXPECT_FLOAT_EQ(saida.current_a, -1.0f);
}

// Rampa: acréscimo = taxa x tempo (5 °C/s por 2 s = +10 °C)
//   Intervalos IRREGULARES (500 ms e 1500 ms) para o teste distinguir
//   "taxa x tempo" de "taxa" simples (com 1000 ms os dois dariam o mesmo).
TEST(AnomalyInjector, RampaAcrescentaTaxaVezesTempo) {
    FakeSource fonte({makeSample(1000, 3.7f, -1.0f, 25.0f),
                      makeSample(1500, 3.7f, -1.0f, 25.0f),
                      makeSample(3000, 3.7f, -1.0f, 25.0f)});
    AnomalyProfileConfig config;
    config.enable_dt_ramp       = true;
    config.ramp_start_ms        = 1000;
    config.ramp_rate_c_per_s    = 5.0f;
    AnomalyInjector injetor(fonte, config);

    BatteryTelemetry saida;
    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.temperature_c, 25.0f);   // início da rampa: +0

    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.temperature_c, 27.5f);   // +2,5 °C (0,5 s)

    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.temperature_c, 35.0f);   // +10 °C (2 s desde o início)
}

// Tensão forçada: dentro da janela, voltage_v = forced_voltage_v
TEST(AnomalyInjector, TensaoForcadaDentroDaJanelaSubstituiATensao) {
    FakeSource fonte({makeSample(1500, 3.7f, -1.0f, 25.0f)});
    AnomalyProfileConfig config;
    config.enable_voltage_violation = true;
    config.v_viol_start_ms          = 1000;
    config.v_viol_end_ms            = 2000;
    config.forced_voltage_v         = 4.8f;
    AnomalyInjector injetor(fonte, config);

    BatteryTelemetry saida;
    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.voltage_v, 4.8f);
    EXPECT_FLOAT_EQ(saida.current_a, -1.0f);       // só a tensão muda
    EXPECT_FLOAT_EQ(saida.temperature_c, 25.0f);
}

// Tensão forçada: fora da janela, inalterada
TEST(AnomalyInjector, TensaoForcadaForaDaJanelaNaoAltera) {
    FakeSource fonte({makeSample(999, 3.7f, -1.0f, 25.0f),
                      makeSample(2001, 3.6f, -1.0f, 25.0f)});
    AnomalyProfileConfig config;
    config.enable_voltage_violation = true;
    config.v_viol_start_ms          = 1000;
    config.v_viol_end_ms            = 2000;
    config.forced_voltage_v         = 4.8f;
    AnomalyInjector injetor(fonte, config);

    BatteryTelemetry saida;
    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.voltage_v, 3.7f);        // 1 ms antes do início

    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.voltage_v, 3.6f);        // 1 ms depois do fim
}

// Bordas da janela (início e fim) incluídas
TEST(AnomalyInjector, BordasDaJanelaSaoIncluidas) {
    FakeSource fonte({makeSample(1000, 3.7f, -1.0f, 25.0f),    // início
                      makeSample(2000, 3.7f, -1.0f, 25.0f)});  // fim
    AnomalyProfileConfig config;
    config.enable_voltage_violation = true;
    config.v_viol_start_ms          = 1000;
    config.v_viol_end_ms            = 2000;
    config.forced_voltage_v         = 4.8f;
    AnomalyInjector injetor(fonte, config);

    BatteryTelemetry saida;
    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.voltage_v, 4.8f);

    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.voltage_v, 4.8f);
}

// reset(): a rampa recomeça do zero
TEST(AnomalyInjector, ResetFazARampaRecomecarDoZero) {
    FakeSource fonte({makeSample(1000, 3.7f, -1.0f, 25.0f),
                      makeSample(2000, 3.7f, -1.0f, 25.0f),
                      makeSample(3000, 3.7f, -1.0f, 25.0f)});
    AnomalyProfileConfig config;
    config.enable_dt_ramp       = true;
    config.ramp_start_ms        = 1000;
    config.ramp_rate_c_per_s    = 5.0f;
    AnomalyInjector injetor(fonte, config);

    BatteryTelemetry saida;
    for (int i = 0; i < 3; ++i) {
        ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    }
    EXPECT_FLOAT_EQ(saida.temperature_c, 35.0f);   // rampa acumulada: +10

    injetor.reset();                               // reinicia a fonte e a rampa

    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.temperature_c, 25.0f);   // de novo +0
    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.temperature_c, 30.0f);   // +5, e não +15
}

// Corrente forçada: o perfil usado no bms_app para provocar OverCurrent
TEST(AnomalyInjector, CorrenteForcadaSoValeDentroDaJanela) {
    FakeSource fonte({makeSample(999, 3.7f, -1.0f, 25.0f),
                      makeSample(1000, 3.7f, -1.0f, 25.0f),
                      makeSample(2001, 3.7f, -1.0f, 25.0f)});
    AnomalyProfileConfig config;
    config.enable_current_violation = true;
    config.i_viol_start_ms          = 1000;
    config.i_viol_end_ms            = 2000;
    config.forced_current_a         = 45.0f;
    AnomalyInjector injetor(fonte, config);

    BatteryTelemetry saida;
    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.current_a, -1.0f);
    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.current_a, 45.0f);
    ASSERT_EQ(injetor.read(saida), DataStatus::Ok);
    EXPECT_FLOAT_EQ(saida.current_a, -1.0f);
}

// Integração: rampa acima do θ e T > Tmax -> SafetyMonitor devolve ThermalRunaway
//   Base 55 °C e rampa de 5 °C/s (θ padrão = 1 °C/s, Tmax = 60 °C):
//     t=0 s -> 55 °C   t=1 s -> 60 °C (não passa de Tmax)   t=2 s -> 65 °C
TEST(AnomalyInjector, RampaAcimaDoThetaComTemperaturaAltaGeraThermalRunaway) {
    FakeSource fonte({makeSample(0,    3.7f, -1.0f, 55.0f),
                      makeSample(1000, 3.7f, -1.0f, 55.0f),
                      makeSample(2000, 3.7f, -1.0f, 55.0f)});
    AnomalyProfileConfig config;
    config.enable_dt_ramp       = true;
    config.ramp_start_ms        = 0;
    config.ramp_rate_c_per_s    = 5.0f;
    AnomalyInjector injetor(fonte, config);
    SafetyMonitor monitor;

    BatteryTelemetry amostra;
    ASSERT_EQ(injetor.read(amostra), DataStatus::Ok);
    EXPECT_EQ(monitor.evaluate(amostra), SafetyEvent::None);

    ASSERT_EQ(injetor.read(amostra), DataStatus::Ok);
    EXPECT_EQ(monitor.evaluate(amostra), SafetyEvent::None);

    ASSERT_EQ(injetor.read(amostra), DataStatus::Ok);
    EXPECT_EQ(monitor.evaluate(amostra), SafetyEvent::ThermalRunaway);
}