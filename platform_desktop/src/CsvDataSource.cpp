#include "bms/CsvDataSource.hpp"

#include <cstddef>   // std::size_t
#include <cstdlib>   // std::strtod: converte texto em número SEM lançar exceção
#include <utility>   // std::move

namespace bms {

namespace {

// Converte um campo de texto em double sem lançar exceção.
// Devolve false se nada foi convertido (o campo não é número).
bool toDouble(const std::string& field, double& value) {
    const char* begin = field.c_str();
    char*       end   = nullptr;
    value = std::strtod(begin, &end);
    return end != begin;
}

}  // namespace

CsvDataSource::CsvDataSource(std::string path, char delimiter, CsvColumns columns)
    : path_(std::move(path)), delimiter_(delimiter), columns_(columns) {}
// [1] Esta lista de inicialização usa std::move(path). Pesquise: o que o move
//     evita aqui, comparado a copiar a string? (e por que "path" é recebido
//     por valor, e não por const&?)

// ---------------------------------------------------------------------
// [2] openStream(): abre (ou reabre) o arquivo
// ---------------------------------------------------------------------
bool CsvDataSource::openStream() {
    if (stream_.is_open()) {
        return true;
    }
    stream_.open(path_);
    // Ao abrir, headerSkipped_ continua false (a 1ª linha é o cabeçalho).
    return stream_.is_open();
}

// ---------------------------------------------------------------------
// [3] read(): uma amostra por chamada
// ---------------------------------------------------------------------
DataStatus CsvDataSource::read(BatteryTelemetry& out) {
    // PASSO 1. Garante o arquivo aberto.
    if (!openStream()) {
        return DataStatus::Error;
    }

    std::string line;

    // PASSO 2. Pula o cabeçalho (uma única vez após abrir/reset).
    if (!headerSkipped_) {
        if (!std::getline(stream_, line)) {
            return DataStatus::EndOfData;  // arquivo vazio
        }
        headerSkipped_ = true;
    }

    // PASSO 3. Lê a próxima linha não vazia.
    for (;;) {
        if (!std::getline(stream_, line)) {
            return DataStatus::EndOfData;
        }
        // Remove o "\r" de arquivos com quebra de linha do Windows (CRLF).
        if (!line.empty() && line.back() == '\r') {
            line.pop_back();
        }
        if (!line.empty()) {
            break;
        }
        // linha vazia: ignora e lê a seguinte
    }

    // PASSO 4. Converte a linha em telemetria.
    if (!parseLine(line, out)) {
        return DataStatus::Error;
    }

    // PASSO 5.
    return DataStatus::Ok;
}

// ---------------------------------------------------------------------
// [4] reset(): volta ao início do arquivo
// ---------------------------------------------------------------------
void CsvDataSource::reset() {
    stream_.close();
    stream_.clear();          // limpa eofbit/failbit; sem isso o próximo
                              // open() herdaria o estado de erro e as
                              // leituras falhariam de imediato.
    headerSkipped_ = false;
}

// ---------------------------------------------------------------------
// [5] parseLine(): uma linha de texto vira um BatteryTelemetry
// ---------------------------------------------------------------------
bool CsvDataSource::parseLine(const std::string& line,
                              BatteryTelemetry& out) const {
    // PASSO 1. Separa em campos pelo delimitador e guarda os que interessam.
    const auto iTime = static_cast<std::size_t>(columns_.time);
    const auto iVolt = static_cast<std::size_t>(columns_.voltage);
    const auto iCurr = static_cast<std::size_t>(columns_.current);
    const auto iTemp = static_cast<std::size_t>(columns_.temperature);

    std::string fTime, fVolt, fCurr, fTemp;
    bool gotTime = false, gotVolt = false, gotCurr = false, gotTemp = false;

    std::size_t start = 0;
    std::size_t index = 0;
    for (;;) {
        const std::size_t pos = line.find(delimiter_, start);
        const std::string field =
            (pos == std::string::npos) ? line.substr(start)
                                       : line.substr(start, pos - start);

        if (index == iTime) { fTime = field; gotTime = true; }
        if (index == iVolt) { fVolt = field; gotVolt = true; }
        if (index == iCurr) { fCurr = field; gotCurr = true; }
        if (index == iTemp) { fTemp = field; gotTemp = true; }

        if (pos == std::string::npos) {
            break;
        }
        start = pos + 1;
        ++index;
    }

    // Linha com menos colunas do que o necessário.
    if (!(gotTime && gotVolt && gotCurr && gotTemp)) {
        return false;
    }

    // PASSO 2. Converte com strtod (sem exceções: o projeto usa -fno-exceptions
    //          no core, e std::stod lançaria std::invalid_argument).
    double time = 0.0, voltage = 0.0, current = 0.0, temperature = 0.0;
    if (!toDouble(fTime, time) || !toDouble(fVolt, voltage) ||
        !toDouble(fCurr, current) || !toDouble(fTemp, temperature)) {
        return false;
    }

    // PASSO 3. Preenche 'out'. Começa de um objeto zerado: soc, soh e rul
    //          ficam em 0 sem precisar citar seus nomes aqui.
    out = BatteryTelemetry{};

    const double timeMs = columns_.time_in_seconds ? time * 1000.0 : time;
    out.timestamp_ms = static_cast<decltype(out.timestamp_ms)>(timeMs + 0.5);
    out.voltage_v     = static_cast<decltype(out.voltage_v)>(voltage);
    out.current_a     = static_cast<decltype(out.current_a)>(current);
    out.temperature_c = static_cast<decltype(out.temperature_c)>(temperature);

    // PASSO 4.
    return true;
}

}  // namespace bms