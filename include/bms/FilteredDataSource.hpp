#pragma once

#include <cstddef>

#include "bms/IDataSource.hpp"
#include "bms/MovingAverageFilter.hpp"
#include "bms/Types.hpp"

namespace bms {

    // Decorador de IDataSource que aplica a média móvel (Req. 1).
    //
    //   fonte interna -> [ FilteredDataSource<N> ] -> quem consome
    //
    // - Tensão, corrente e temperatura saem como a média das últimas N amostras
    //   (ou de todas, enquanto houver menos de N).
    // - TODOS os outros campos (timestamp_ms, soc, soh, rul) passam como vieram
    //   da fonte: o MovingAverageFilter não calcula tempo, e o monitor precisa
    //   do instante real da amostra para o dT/dt.
    // - Fim de dados e erro da fonte interna são repassados sem alterar 'out'.
    //
    // Req. 7 e 8: template com corpo no .hpp; o buffer é um std::array dentro do
    // objeto, sem new e sem std::string. Custo constante por read() (N fixo).
    template <std::size_t N>
    class FilteredDataSource final : public IDataSource {
    public:
        explicit FilteredDataSource(IDataSource& inner) : inner_(inner) {}

        DataStatus read(BatteryTelemetry& out) override {
            BatteryTelemetry raw{};
            const DataStatus status = inner_.read(raw);
            if (status != DataStatus::Ok) {
                return status;
            }

            filter_.push(raw);
            const BatteryTelemetry average = filter_.value();

            out = raw;                              // mantém timestamp, soc, soh, rul
            out.voltage_v     = average.voltage_v;
            out.current_a     = average.current_a;
            out.temperature_c = average.temperature_c;
            return DataStatus::Ok;
        }

        // Reinicia a fonte interna E a janela: sem isso, a primeira média da
        // nova execução misturaria amostras do fim da execução anterior.
        void reset() override {
            inner_.reset();
            filter_ = MovingAverageFilter<N>{};
        }

    private:
        IDataSource& inner_;
        MovingAverageFilter<N> filter_{};
    };

}  // namespace bms