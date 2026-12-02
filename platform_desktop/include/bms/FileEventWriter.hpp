#pragma once

#include <cstddef>
#include <fstream>
#include <string>

#include "bms/IEventSink.hpp"

namespace bms {

    // Gravador de auditoria em arquivo texto cronológico (Req. 5).
    //
    // Mora na camada PLATFORM_DESKTOP, fora do core: usa std::string e
    // <fstream> (Req. 7). O core só deposita EventRecord no buffer circular;
    // quem esvazia o buffer e grava é este gravador, chamado FORA do ciclo de
    // supervisão (nunca de dentro de CoreController::tick()).
    //
    // Uma linha por evento, na ordem em que saem do buffer (a mais antiga
    // primeiro):
    // O instante sai em SEGUNDOS com 3 casas, igual à coluna Time do CSV, para
    // conferir na mão (o core trabalha em ms; a conversão é só de exibição).
    //   t=1005.844s | SafetyViolation | Nominal -> Nominal | OverCurrent | V=4.14526 I=45 T=7.63701
    class FileEventWriter {
    public:
        explicit FileEventWriter(std::string path);

        // Cria (ou zera) o arquivo e escreve o cabeçalho. false se não abriu.
        bool open();
        bool isOpen() const;

        bool write(const EventRecord& record);

        // Esvazia 'source' (qualquer tipo com bool pop(EventRecord&), como o
        // RingBufferEventSink<N>) e grava tudo. Devolve quantos registros gravou.
        template <typename Source>
        std::size_t drain(Source& source) {
            if (!isOpen()) {
                return 0;
            }
            EventRecord record;
            std::size_t written = 0;
            while (source.pop(record)) {
                if (write(record)) {
                    ++written;
                }
            }
            out_.flush();
            return written;
        }

        // Linha de comentário no arquivo (prefixo "# "): origem dos dados,
        // injeções ativas etc.
        void writeNote(const std::string& text);

        // Registra no arquivo que o buffer sobrescreveu 'lost' registros.
        void writeLostSummary(std::size_t lost);

    private:
        std::string  path_;
        std::ofstream out_;
    };

}  // namespace bms
