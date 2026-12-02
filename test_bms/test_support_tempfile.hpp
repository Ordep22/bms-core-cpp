#pragma once

// Apoio aos testes de arquivo: caminho temporário único, apagado no fim.
// Os testes NUNCA dependem de arquivos do projeto (data_csv/...): cada teste
// cria o que precisa, em pasta temporária, e roda em qualquer máquina.

#include <atomic>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <string>
#include <vector>

namespace testsupport {

    class TempFile {
    public:
        explicit TempFile(const std::string& tag) {
            static std::atomic<int> counter{0};
            path_ = std::filesystem::temp_directory_path() /
                    ("bms_test_" + tag + "_" + std::to_string(counter++) + ".tmp");
            std::filesystem::remove(path_);   // garante que não existe
        }
        ~TempFile() {
            std::error_code ec;
            std::filesystem::remove(path_, ec);
        }
        TempFile(const TempFile&) = delete;
        TempFile& operator=(const TempFile&) = delete;

        std::string path() const { return path_.string(); }

        // Cria o arquivo com este conteúdo exato (inclusive "\r\n", se o teste quiser).
        void write(const std::string& content) const {
            std::ofstream out(path_, std::ios::binary | std::ios::trunc);
            out << content;
        }

        // Lê o arquivo inteiro em linhas (sem o '\n').
        std::vector<std::string> lines() const {
            std::vector<std::string> result;
            std::ifstream in(path_);
            std::string line;
            while (std::getline(in, line)) {
                result.push_back(line);
            }
            return result;
        }

    private:
        std::filesystem::path path_;
    };

}  // namespace testsupport