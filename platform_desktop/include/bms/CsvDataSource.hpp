/*
Cabeçalho .csv file
Voltage_measured,Current_measured,Temperature_measured,Current_load,Voltage_load,Time
4.246711253516259,0.0002523886105860831,6.212696115916043,0.0002,0.0,0.0
4.246764125510136,-0.0014110647362388163,6.234018870000787,0.0002,4.262,9.36
*/

#pragma once

#include <cstdint>
#include <fstream>
#include <string>
#include "bms/IDataSource.hpp"

namespace bms {

    struct CsvColumns {
        std::size_t voltage{1};
        std::size_t current{1};
        std::size_t temperature{1};
        std::size_t current_load{1};
        std::size_t voltage_load{1};
        std::size_t time{0};
        bool time_in_seconds{true};
    };

    // Fonte de telemetria a partir de um arquivo CSV (Req. 1).
    //
    // Mora na camada PLATFORM_DESKTOP, FORA do core: usa std::string e
    // <fstream>, que o Req. 7 proíbe no core. Por isso este header está em
    // platform_desktop/include/bms/ e o .cpp em platform_desktop/src/.
    //
    // O core só enxerga o IDataSource. A troca por outra fonte (UART, no alvo)
    // não muda nada no CoreController.
    class CsvDataSource final : public IDataSource {
    public:
        // Não abre o arquivo aqui: sem exceções, o construtor não tem como
        // avisar de uma falha. A abertura acontece na primeira leitura, que
        // pode devolver DataStatus::Error.
        explicit CsvDataSource(std::string path, char delimiter = ',', CsvColumns columns = CsvColumns{});

        DataStatus read(BatteryTelemetry& out) override;
        void reset() override;

    private:
        bool openStream();
        bool parseLine(const std::string& line, BatteryTelemetry& out) const;

        std::string   path_;
        char          delimiter_;
        CsvColumns    columns_;
        std::ifstream stream_;
        bool          headerSkipped_{false};
    };

}