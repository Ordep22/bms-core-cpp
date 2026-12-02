// Cadeia completa do Req. 5:
//   CSV -> FilteredDataSource -> AnomalyInjector -> CoreController
//        -> RingBufferEventSink -> arquivo
//
// Uso: bms_app [serie.csv] [saida.txt] [--sem-injecao] [healthy|aged|eol]

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <sstream>
#include <string>

#include "bms/AnomalyInjector.hpp"
#include "bms/CoreController.hpp"
#include "bms/CsvDataSource.hpp"
#include "bms/FileEventWriter.hpp"
#include "bms/FilteredDataSource.hpp"
#include "bms/ManualClock.hpp"
#include "bms/ProfileEstimateModel.hpp"
#include "bms/RingBufferEventSink.hpp"

namespace {

constexpr std::size_t   kRingCapacity   = 16;
constexpr std::size_t   kDrainThreshold = kRingCapacity / 2;
constexpr std::size_t   kFilterWindow   = 5;   // amostras da média móvel
constexpr std::size_t   kPrintEvery     = 50;
constexpr std::uint32_t kDeadlineMs     = 20000;  // maior intervalo do CSV: ~14 s

}  // namespace

int main(int argc, char** argv) {
    const std::string csvPath = (argc > 1) ? argv[1] : "data_csv/00001.csv";
    const std::string logPath = (argc > 2) ? argv[2] : "audit_blackbox.txt";
    const bool inject = !((argc > 3) && (std::string(argv[3]) == "--sem-injecao"));

    // 1. Fonte: CSV da NASA (colunas: V, I, T, Current_load, Voltage_load, Time)
    bms::CsvColumns columns;
    columns.voltage         = 0;
    columns.current         = 1;
    columns.temperature     = 2;
    columns.time            = 5;
    columns.time_in_seconds = true;
    bms::CsvDataSource csv(csvPath, ',', columns);

    // 2. Injetor: sobrecorrente forçada entre 1000 s e 1015 s
    bms::AnomalyProfileConfig profile;
    profile.enable_current_violation = inject;
    profile.i_viol_start_ms          = 1000000;
    profile.i_viol_end_ms            = 1015000;
    profile.forced_current_a         = 45.0f;
    // Cadeia de ingestão (Req. 1): CSV -> média móvel -> injetor.
    // O filtro vem ANTES do injetor de propósito: a anomalia é injetada no
    // sinal já condicionado e chega ao monitor com a magnitude configurada.
    // Com o filtro depois, uma janela de 15 s (1 a 2 amostras na série) seria
    // diluída pela média e a sobrecorrente de 45 A não passaria do limite.
    bms::FilteredDataSource<kFilterWindow> filtered(csv);
    bms::AnomalyInjector source(filtered, profile);

    // 3. Controlador com sink e relógio injetados. O relógio segue o
    //    timestamp da série: a auditoria sai no tempo do dado (reproduzível).
    bms::RingBufferEventSink<kRingCapacity> ring;
    bms::ManualClock clock;
    // Modelo de estimativa (Req. 4): emulador por perfil. A faixa de tensão
    // acompanha os limites do monitor abaixo.
    bms::EstimateProfile estProfile = bms::EstimateProfile::Healthy;
    if (argc > 4) {
        const std::string name = argv[4];
        if (name == "aged") { estProfile = bms::EstimateProfile::Aged; }
        else if (name == "eol") { estProfile = bms::EstimateProfile::EndOfLife; }
    }
    bms::ProfileEstimateModel model(estProfile, 2.4f, 4.3f);

    bms::CoreController controller(ring, clock, model, kDeadlineMs);

    bms::SafetyThresholds thresholds;
    thresholds.max_voltage_v = 4.3f;   // a série começa em 4,247 V
    thresholds.min_voltage_v = 2.4f;   // e termina perto de 2,47 V
    controller.setThresholds(thresholds);

    // 4. Gravador: roda fora do tick(), nunca dentro do ciclo de supervisão
    bms::FileEventWriter writer(logPath);
    if (!writer.open()) {
        std::cerr << "Nao foi possivel abrir " << logPath << " para escrita\n";
        return 1;
    }

    // Rastreabilidade: o arquivo diz de onde vieram os dados e o que foi
    // alterado, para conferir cada linha contra o CSV.
    writer.writeNote("fonte: " + csvPath);
    writer.writeNote("filtro: media movel de " + std::to_string(kFilterWindow) +
                     " amostras (V, I e T), aplicada antes da injecao");
    if (inject) {
        std::ostringstream note;
        note.setf(std::ios::fixed);
        note.precision(3);
        note << "INJECAO: corrente forcada em " << profile.forced_current_a
             << " A entre t=" << profile.i_viol_start_ms / 1000.0
             << "s e t=" << profile.i_viol_end_ms / 1000.0
             << "s (nesse intervalo I NAO e o valor do CSV)";
        writer.writeNote(note.str());
    } else {
        writer.writeNote("sem injecao: V, I e T vem direto do CSV");
    }

    controller.start();

    bms::BatteryTelemetry sample;
    bms::DataStatus status = bms::DataStatus::Ok;
    std::size_t samples = 0;
    bool rearmDemoDone = false;

    while ((status = source.read(sample)) == bms::DataStatus::Ok) {
        clock.set(sample.timestamp_ms);
        controller.tick(sample);
        ++samples;

        // CLI (Req. 6): só LÊ o estado e a última estimativa; uma linha a
        // cada kPrintEvery amostras.
        if ((samples % kPrintEvery) == 1) {
            const bms::Estimate e = controller.lastEstimate();
            std::cout << "t=" << sample.timestamp_ms / 1000.0 << "s"
                      << " V=" << sample.voltage_v
                      << " I=" << sample.current_a
                      << " T=" << sample.temperature_c
                      << " | SoC=" << e.soc_percentage
                      << "% SoH=" << e.soh_percentage
                      << "% RUL=" << e.rul_cycles
                      << (e.valid ? "" : " (invalida)")
                      << " | estado=" << static_cast<int>(controller.state()) << "\n";
        }

        // Demonstração do rearme: depois da janela de anomalia o Failsafe
        // continua retentivo; o 1º pedido é recusado (caracterização
        // desligada) e o 2º, aceito.
        if (!rearmDemoDone &&
            controller.state() == bms::SystemState::EmergencyFailsafe &&
            sample.timestamp_ms > profile.i_viol_end_ms) {
            controller.requestRearm();
            controller.setCharacterizationMode(true);
            controller.requestRearm();
            rearmDemoDone = true;
        }

        if (ring.size() >= kDrainThreshold) {
            writer.drain(ring);
        }
    }

    if (status == bms::DataStatus::Error) {
        std::cerr << "Erro ao ler " << csvPath << "\n";
    }

    writer.drain(ring);
    writer.writeLostSummary(ring.lost());

    std::cout << "Amostras processadas: " << samples << "\n"
              << "Estado final: " << static_cast<int>(controller.state()) << "\n"
              << "Eventos perdidos: " << ring.lost() << "\n"
              << "Auditoria em: " << logPath << "\n";

    return (status == bms::DataStatus::Error) ? 1 : 0;
}
