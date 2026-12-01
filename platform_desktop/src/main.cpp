// Cadeia completa do Req. 5:
//   CSV -> AnomalyInjector -> CoreController -> RingBufferEventSink -> arquivo
//
// Uso: bms_app [serie.csv] [saida.txt]

#include <cstddef>
#include <cstdint>
#include <iostream>
#include <string>

#include "bms/AnomalyInjector.hpp"
#include "bms/CoreController.hpp"
#include "bms/CsvDataSource.hpp"
#include "bms/FileEventWriter.hpp"
#include "bms/ManualClock.hpp"
#include "bms/RingBufferEventSink.hpp"

namespace {

constexpr std::size_t   kRingCapacity   = 16;
constexpr std::size_t   kDrainThreshold = kRingCapacity / 2;
constexpr std::uint32_t kDeadlineMs     = 20000;  // maior intervalo do CSV: ~14 s

}  // namespace

int main(int argc, char** argv) {
    const std::string csvPath = (argc > 1) ? argv[1] : "data_csv/00001.csv";
    const std::string logPath = (argc > 2) ? argv[2] : "audit_blackbox.txt";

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
    profile.enable_current_violation = true;
    profile.i_viol_start_ms          = 1000000;
    profile.i_viol_end_ms            = 1015000;
    profile.forced_current_a         = 45.0f;
    bms::AnomalyInjector source(csv, profile);

    // 3. Controlador com sink e relógio injetados. O relógio segue o
    //    timestamp da série: a auditoria sai no tempo do dado (reproduzível).
    bms::RingBufferEventSink<kRingCapacity> ring;
    bms::ManualClock clock;
    bms::CoreController controller(ring, clock, kDeadlineMs);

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

    controller.start();

    bms::BatteryTelemetry sample;
    bms::DataStatus status = bms::DataStatus::Ok;
    std::size_t samples = 0;
    bool rearmDemoDone = false;

    while ((status = source.read(sample)) == bms::DataStatus::Ok) {
        clock.set(sample.timestamp_ms);
        controller.tick(sample);
        ++samples;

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
