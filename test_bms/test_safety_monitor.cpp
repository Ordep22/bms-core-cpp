// tests/test_safety_monitor.cpp
// =====================================================================
// SafetyMonitor   (Req. 2: Monitoramento e Proteção)
// ---------------------------------------------------------------------
// O QUE É
//   Classe supervisora dedicada. A cada amostra bruta avalia sobretensão,
//   subtensão e sobrecorrente contra limites configuráveis e aplica o
//   detector térmico de dois limiares acoplados do CONOPS (Seção 2.7.1):
//       T > Tmax   E   dT/dt > θ crítico
//   Devolve UM SafetyEvent por amostra. Quem decide o que fazer com o
//   evento é a máquina de estados, não o monitor.
//
// POR QUE É ASSIM
//   - Opera sobre a amostra BRUTA, sem filtro (sem atraso de grupo).
//   - Classe concreta, sem funções virtuais no caminho da detecção (Req. 8).
//   - Sem exceções e sem alocação: o resultado é um tipo enumerado.
//   - Custo constante por amostra.
//   - Guarda a amostra anterior num membro (sem alocação) para o dT/dt.
//
// CONTRATO TESTADO
//   [D] = decisão a registrar aqui quando for tomada.
//   - Amostra dentro dos limites ........... None
//   - V > Vmax ............................. OverVoltage
//   - V < Vmin ............................. UnderVoltage
//   - corrente |I| acima do limite ......... OverCurrent        [D1: módulo]
//   - Valor exatamente no limite ........... None (violação só além do limite) [D2]
//   - T > Tmax E dT/dt > θ ................. ThermalRunaway
//   - Só um dos dois limiares térmicos ..... None  [D3: aceita; limitação conhecida, no radar]
//   - Primeira amostra (sem anterior) ...... dT/dt não é avaliado
//   - Intervalo de tempo igual a zero ...... sem divisão por zero
//   - Mais de uma violação na amostra ...... ThermalRunaway > OverCurrent > OverVoltage > UnderVoltage [D4]
//   - setThresholds() ...................... novos limites valem na amostra seguinte
// =====================================================================

#include <gtest/gtest.h>

#include <cstdint>

#include "bms/SafetyMonitor.hpp"
#include "bms/Types.hpp"

using bms::BatteryTelemetry;
using bms::SafetyEvent;
using bms::SafetyMonitor;
using bms::SafetyThresholds;

namespace {

// Auxiliar: amostra com os três canais e o instante de medição.
// DICA: o timestamp é necessário para o dT/dt (diferença entre duas
//       amostras dividida pelo intervalo de tempo).
BatteryTelemetry makeSample(float tensao, float corrente,
                            float temperatura, uint32_t t_ms) {
    BatteryTelemetry sample;
    sample.voltage_v     = tensao;
    sample.current_a     = corrente;
    sample.temperature_c = temperatura;
    sample.timestamp_ms  = t_ms;
    return sample;
}

// Valores "seguros" para partir deles (dentro dos limites padrão de
// SafetyThresholds: 2.8 a 4.2 V, 30 A, 60 °C).
// DICA: um teste que viola UM limite parte de uma amostra nominal e muda
//       só aquele campo. Assim o motivo da falha fica claro.
constexpr float kTensaoNominal       = 3.7f;
constexpr float kCorrenteNominal     = -1.0f;   // descarga: sinal negativo no CSV da NASA
constexpr float kTemperaturaNominal  = 25.0f;

BatteryTelemetry makeNominalSample(uint32_t t_ms = 0) {
    return makeSample(kTensaoNominal, kCorrenteNominal, kTemperaturaNominal, t_ms);
}

}  // namespace

// ---------------------------------------------------------------------
// Teste 1. Amostra nominal
// Comportamento: amostra dentro de todos os limites -> SafetyEvent::None
// ATENÇÃO: com o monitor "vazio" (sempre devolve None) este teste PASSA.
//          Um teste que passa antes de existir código não prova nada.
//          Ele só vale em par com os testes de violação.
// ---------------------------------------------------------------------
TEST(SafetyMonitor, AmostraNominalNaoGeraEvento) {
    // Arrange: monitor com limites padrão
    SafetyMonitor monitor;
    // Act:     evaluate() de uma amostra nominal
    const SafetyEvent evento = monitor.evaluate(makeNominalSample());
    // Assert:  nenhum evento
    EXPECT_EQ(evento, SafetyEvent::None);
}

// ---------------------------------------------------------------------
// Teste 2. Sobretensão
// Comportamento: V acima do limite -> SafetyEvent::OverVoltage
// DICA: use um valor claramente acima (não no limite; isso é o teste 4).
// ---------------------------------------------------------------------
TEST(SafetyMonitor, TensaoAcimaDoLimiteGeraSobretensao) {
    SafetyMonitor monitor;
    const BatteryTelemetry amostra = makeSample(4.5f, kCorrenteNominal, kTemperaturaNominal, 0);

    EXPECT_EQ(monitor.evaluate(amostra), SafetyEvent::OverVoltage);
}

// Teste 3. Subtensão: V abaixo do mínimo -> UnderVoltage
TEST(SafetyMonitor, TensaoAbaixoDoMinimoGeraSubtensao) {
    SafetyMonitor monitor;
    const BatteryTelemetry amostra = makeSample(2.0f, kCorrenteNominal, kTemperaturaNominal, 0);

    EXPECT_EQ(monitor.evaluate(amostra), SafetyEvent::UnderVoltage);
}

// Teste 4. Fronteira: V exatamente no limite [D2]
//   DICA: escreva a decisão no cabeçalho e o teste a confirma.
//   Violação só além do limite: estritamente maior/menor, nunca >= ou <=.
//   Vale também para a corrente e para a temperatura do detector térmico.
TEST(SafetyMonitor, ValorExatamenteNoLimiteNaoGeraEvento) {
    const SafetyThresholds limites;  // padrão

    {   // V == Vmax
        SafetyMonitor monitor;
        EXPECT_EQ(monitor.evaluate(makeSample(limites.max_voltage_v, kCorrenteNominal,
                                              kTemperaturaNominal, 0)),
                  SafetyEvent::None);
    }
    {   // V == Vmin
        SafetyMonitor monitor;
        EXPECT_EQ(monitor.evaluate(makeSample(limites.min_voltage_v, kCorrenteNominal,
                                              kTemperaturaNominal, 0)),
                  SafetyEvent::None);
    }
    {   // |I| == Imax (positiva e negativa)
        SafetyMonitor monitor;
        EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, limites.max_current_a,
                                              kTemperaturaNominal, 0)),
                  SafetyEvent::None);
        EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, -limites.max_current_a,
                                              kTemperaturaNominal, 1000)),
                  SafetyEvent::None);
    }
    {   // T == Tmax com dT/dt muito acima de θ: T não passou do limite
        SafetyMonitor monitor;
        EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 50.0f, 0)),
                  SafetyEvent::None);
        EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal,
                                              limites.max_temperature_c, 1000)),  // +10 °C/s
                  SafetyEvent::None);
    }
}

// Teste 5. Sobrecorrente [D1]
//   DICA: confira no CSV da NASA se a corrente de descarga aparece com
//         sinal negativo. Isso muda como o limite é comparado.
//   Confirmado: a descarga vem NEGATIVA (cerca de -1 A). O limite vale para
//   o MÓDULO: -45 A e +45 A são sobrecorrente; -1 A (descarga normal) não é.
TEST(SafetyMonitor, SobrecorrenteUsaOModuloDaCorrente) {
    {
        SafetyMonitor monitor;
        EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, 45.0f, kTemperaturaNominal, 0)),
                  SafetyEvent::OverCurrent);
    }
    {
        SafetyMonitor monitor;
        EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, -45.0f, kTemperaturaNominal, 0)),
                  SafetyEvent::OverCurrent);
    }
    {
        SafetyMonitor monitor;  // descarga normal, sinal negativo, módulo pequeno
        EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, -1.0f, kTemperaturaNominal, 0)),
                  SafetyEvent::None);
    }
}

// Teste 6. Só T > Tmax, com variação lenta [D3]
//   T = 65 °C (acima de Tmax = 60) mas subindo só 0,5 °C/s (θ = 1 °C/s).
//   Limitação conhecida L1: superaquecimento lento não é detectado.
TEST(SafetyMonitor, SoTemperaturaAltaComVariacaoLentaNaoGeraEvento) {
    SafetyMonitor monitor;
    EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 65.0f, 0)),
              SafetyEvent::None);
    EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 65.5f, 1000)),
              SafetyEvent::None);  // 0,5 °C/s
}

// Teste 7. Só dT/dt > θ, com T abaixo de Tmax -> None (limiares ACOPLADOS)
TEST(SafetyMonitor, SoVariacaoRapidaComTemperaturaBaixaNaoGeraEvento) {
    SafetyMonitor monitor;
    EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 30.0f, 0)),
              SafetyEvent::None);
    EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 35.0f, 1000)),
              SafetyEvent::None);  // 5 °C/s, mas T = 35 < 60
}

// Teste 8. T > Tmax E dT/dt > θ -> ThermalRunaway
//   DICA: duas amostras. Escolha os instantes para o dT/dt ser fácil de
//         calcular de cabeça (por exemplo, 1000 ms entre elas).
//   55 °C -> 65 °C em 1000 ms: dT/dt = 10 °C/s (> θ = 1) e T = 65 > 60.
TEST(SafetyMonitor, TemperaturaAltaEVariacaoRapidaGeraThermalRunaway) {
    SafetyMonitor monitor;
    EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 55.0f, 0)),
              SafetyEvent::None);
    EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 65.0f, 1000)),
              SafetyEvent::ThermalRunaway);
}

// Teste 9. Primeira amostra com T muito alta -> sem ThermalRunaway
//   Sem amostra anterior não há dT/dt (P4).
TEST(SafetyMonitor, PrimeiraAmostraNaoAvaliaVariacaoDeTemperatura) {
    SafetyMonitor monitor;
    EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 100.0f, 0)),
              SafetyEvent::None);
}

// Teste 10. Duas amostras com o mesmo timestamp -> não trava, sem divisão por zero
//   Inclui o instante ATUAL menor que o anterior: timestamp_ms é uint32_t
//   sem sinal, e "atual - anterior" daria um número gigante.
TEST(SafetyMonitor, MesmoTimestampNaoDivideporZero) {
    {
        SafetyMonitor monitor;
        EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 55.0f, 500)),
                  SafetyEvent::None);
        EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 65.0f, 500)),
                  SafetyEvent::None);  // intervalo zero: dT/dt não avaliado
    }
    {
        SafetyMonitor monitor;
        EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 55.0f, 2000)),
                  SafetyEvent::None);
        EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 65.0f, 1000)),
                  SafetyEvent::None);  // instante voltou no tempo
    }
}

// Teste 11. Duas violações na mesma amostra [D4]
//   Prioridade: ThermalRunaway > OverCurrent > OverVoltage > UnderVoltage.
//   (OverVoltage e UnderVoltage não coexistem: V não está acima e abaixo.)
TEST(SafetyMonitor, DuasViolacoesRespeitamPrioridade) {
    {   // OverCurrent > OverVoltage
        SafetyMonitor monitor;
        EXPECT_EQ(monitor.evaluate(makeSample(4.5f, 45.0f, kTemperaturaNominal, 0)),
                  SafetyEvent::OverCurrent);
    }
    {   // OverCurrent > UnderVoltage
        SafetyMonitor monitor;
        EXPECT_EQ(monitor.evaluate(makeSample(2.0f, 45.0f, kTemperaturaNominal, 0)),
                  SafetyEvent::OverCurrent);
    }
    {   // ThermalRunaway > OverCurrent (e > OverVoltage)
        SafetyMonitor monitor;
        EXPECT_EQ(monitor.evaluate(makeSample(kTensaoNominal, kCorrenteNominal, 55.0f, 0)),
                  SafetyEvent::None);
        EXPECT_EQ(monitor.evaluate(makeSample(4.5f, 45.0f, 65.0f, 1000)),
                  SafetyEvent::ThermalRunaway);
    }
}

// Teste 12. setThresholds(): a mesma amostra muda de resultado
//   4,0 V é nominal com o limite padrão (4,2 V); com Vmax = 3,9 V vira
//   OverVoltage. Os novos limites valem a partir da amostra seguinte.
TEST(SafetyMonitor, SetThresholdsMudaOResultadoDaMesmaAmostra) {
    SafetyMonitor monitor;
    const BatteryTelemetry amostra = makeSample(4.0f, kCorrenteNominal, kTemperaturaNominal, 0);

    EXPECT_EQ(monitor.evaluate(amostra), SafetyEvent::None);

    SafetyThresholds novos;
    novos.max_voltage_v = 3.9f;
    monitor.setThresholds(novos);

    EXPECT_EQ(monitor.evaluate(amostra), SafetyEvent::OverVoltage);
}