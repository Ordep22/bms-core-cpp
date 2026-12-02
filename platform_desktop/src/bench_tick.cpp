// Req. 8: evidência de tempo real do CoreController::tick().
//
//   (a) ZERO alocações dinâmicas dentro do laço de ticks, medido com o
//       operator new GLOBAL substituído por uma versão que conta chamadas;
//   (b) tempo de tick(): média, P99,9 e máximo em N ciclos (padrão 10^6).
//
// Dois cenários:
//   nominal : amostras dentro dos limites (caminho comum)
//   eventos : a cada 1000 ciclos uma sobrecorrente, seguida de rearme
//             (exercita Failsafe, transições, emit() e push() no buffer)
//
// Uso:  bms_bench [ciclos]
// Saída: tabela em texto; código de retorno 1 se houve alguma alocação.
//
// ATENÇÃO: compile em Release (-O2) para os tempos terem significado:
//   cmake -S . -B build-release -DCMAKE_BUILD_TYPE=Release
//   cmake --build build-release && ./build-release/bms_bench

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <new>

#include "bms/CoreController.hpp"
#include "bms/ManualClock.hpp"
#include "bms/ProfileEstimateModel.hpp"
#include "bms/RingBufferEventSink.hpp"

// ---------------------------------------------------------------------
// Contador de alocações: substitui o operator new global deste executável.
// Qualquer "new" (inclusive dentro de std::string, std::vector, etc.) passa
// por aqui. Só new/new[] são contados; delete apenas libera.
// ---------------------------------------------------------------------
namespace {
std::size_t g_allocCount = 0;
}

void* operator new(std::size_t size) {
    ++g_allocCount;
    if (void* p = std::malloc(size != 0 ? size : 1)) {
        return p;
    }
    std::abort();
}
void* operator new[](std::size_t size) {
    ++g_allocCount;
    if (void* p = std::malloc(size != 0 ? size : 1)) {
        return p;
    }
    std::abort();
}
void operator delete(void* p) noexcept { std::free(p); }
void operator delete[](void* p) noexcept { std::free(p); }
void operator delete(void* p, std::size_t) noexcept { std::free(p); }
void operator delete[](void* p, std::size_t) noexcept { std::free(p); }

namespace {

using Clock = std::chrono::steady_clock;

constexpr std::size_t kMaxCycles     = 2000000;   // tamanho do vetor de medidas
constexpr std::size_t kDefaultCycles = 1000000;   // Req. 8: >= 10^6 ciclos
constexpr std::size_t kEventPeriod   = 1000;

// Armazenamento FIXO das medidas (ns): nada de vector durante a medição.
std::uint32_t g_ns[kMaxCycles];

struct Result {
    std::size_t   cycles{0};
    std::size_t   allocs{0};
    double        mean_ns{0.0};
    std::uint32_t p999_ns{0};
    std::uint32_t max_ns{0};
    std::size_t   lost{0};
};

std::uint32_t percentile(std::size_t n, double p) {
    // g_ns já está ordenado. Índice do menor valor que cobre p do total.
    std::size_t idx = static_cast<std::size_t>(p * static_cast<double>(n));
    if (idx >= n) {
        idx = n - 1;
    }
    return g_ns[idx];
}

Result run(std::size_t cycles, bool withEvents) {
    // Tudo é criado ANTES da medição; o controlador não aloca depois disso.
    bms::RingBufferEventSink<64> ring;
    bms::ManualClock clock;
    bms::ProfileEstimateModel model(bms::EstimateProfile::Healthy, 2.4f, 4.3f);
    bms::CoreController controller(ring, clock, model, 0);
    controller.setCharacterizationMode(true);
    controller.start();

    bms::BatteryTelemetry sample;
    sample.current_a     = -1.0f;
    sample.temperature_c = 25.0f;

    const std::size_t allocBefore = g_allocCount;

    for (std::size_t i = 0; i < cycles; ++i) {
        const auto ms = static_cast<std::uint32_t>(i * 100);   // 10 Hz simulado
        sample.timestamp_ms = ms;
        sample.voltage_v    = 3.6f + 0.1f * static_cast<float>(i % 100) / 100.0f;
        sample.current_a    = (withEvents && (i % kEventPeriod) == kEventPeriod - 1)
                                  ? 45.0f : -1.0f;
        clock.set(ms);

        const auto t0 = Clock::now();
        controller.tick(sample);
        const auto t1 = Clock::now();

        g_ns[i] = static_cast<std::uint32_t>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());

        // Rearme fora da região cronometrada, mas dentro da contagem de new.
        if (withEvents && controller.state() == bms::SystemState::EmergencyFailsafe) {
            controller.requestRearm();
        }
    }

    Result r;
    r.cycles = cycles;
    r.allocs = g_allocCount - allocBefore;   // lido ANTES de qualquer impressão
    r.lost   = ring.lost();

    double sum = 0.0;
    for (std::size_t i = 0; i < cycles; ++i) {
        sum += static_cast<double>(g_ns[i]);
    }
    r.mean_ns = sum / static_cast<double>(cycles);

    std::sort(g_ns, g_ns + cycles);
    r.p999_ns = percentile(cycles, 0.999);
    r.max_ns  = g_ns[cycles - 1];
    return r;
}

// Custo de ler o relógio duas vezes seguidas: é somado a cada medida acima.
double clockOverheadNs() {
    constexpr std::size_t kN = 100000;
    double sum = 0.0;
    for (std::size_t i = 0; i < kN; ++i) {
        const auto t0 = Clock::now();
        const auto t1 = Clock::now();
        sum += static_cast<double>(
            std::chrono::duration_cast<std::chrono::nanoseconds>(t1 - t0).count());
    }
    return sum / static_cast<double>(kN);
}

void print(const char* name, const Result& r) {
    std::printf("%-8s | ciclos=%zu | new=%zu | media=%.1f ns | P99.9=%u ns | max=%u ns | eventos perdidos no buffer=%zu\n",
                name, r.cycles, r.allocs, r.mean_ns,
                static_cast<unsigned>(r.p999_ns), static_cast<unsigned>(r.max_ns), r.lost);
}

}  // namespace

int main(int argc, char** argv) {
    std::size_t cycles = kDefaultCycles;
    if (argc > 1) {
        const long v = std::atol(argv[1]);
        if (v > 0) {
            cycles = static_cast<std::size_t>(v);
        }
    }
    if (cycles > kMaxCycles) {
        cycles = kMaxCycles;
    }

    const double overhead = clockOverheadNs();
    const Result nominal  = run(cycles, false);
    const Result events   = run(cycles, true);

    std::printf("Req. 8: tick() em %zu ciclos por cenario\n", cycles);
    std::printf("Sobrecusto de ler o relogio 2x: %.1f ns (esta dentro de cada medida)\n", overhead);
    print("nominal", nominal);
    print("eventos", events);
    std::printf("Alocacoes dentro do laco: %zu\n", nominal.allocs + events.allocs);

    return (nominal.allocs + events.allocs) == 0 ? 0 : 1;
}