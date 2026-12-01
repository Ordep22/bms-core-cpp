#pragma once

#include <array>
#include <cstddef>

#include "bms/IEventSink.hpp"

namespace bms {

// Buffer circular de tamanho N fixo em tempo de compilação (Req. 5 e 8).
//
//   - push() e pop() têm custo constante: sem laço, sem alocação.
//   - O armazenamento é um std::array dentro do objeto (sem "new", Req. 8 i).
//   - É template, então os corpos ficam no .hpp.
//
// Estado:
//   head_  : posição onde o próximo registro será escrito
//   tail_  : posição do registro mais antigo (o próximo a sair)
//   count_ : quantidade de registros guardados (0..N)
//   lost_  : quantidade de registros sobrescritos por falta de espaço
//
// Política de buffer cheio ("caixa-preta"): push() sobrescreve o registro
// mais antigo e incrementa lost_, para não perder o evento mais recente
// (ex.: entrada em Failsafe).
//   push() devolve true  -> guardou sem perder nada;
//   push() devolve false -> guardou, mas apagou o mais antigo.
template <std::size_t N>
class RingBufferEventSink final : public IEventSink {
    static_assert(N > 0, "RingBufferEventSink precisa de N > 0");

public:
    RingBufferEventSink() = default;

    bool push(const EventRecord& record) override {
        const bool wasFull = (count_ == N);

        if (wasFull) {
            tail_ = (tail_ + 1) % N;  // descarta o mais antigo
            --count_;
            ++lost_;
        }

        buffer_[head_] = record;
        head_ = (head_ + 1) % N;
        ++count_;

        return !wasFull;
    }

    // Retira o registro mais antigo para 'out'. Devolve false se vazio
    // (e não altera 'out').
    bool pop(EventRecord& out) {
        if (count_ == 0) {
            return false;
        }

        out = buffer_[tail_];
        tail_ = (tail_ + 1) % N;
        --count_;
        return true;
    }

    std::size_t size() const noexcept { return count_; }
    constexpr std::size_t capacity() const noexcept { return N; }
    std::size_t lost() const noexcept { return lost_; }
    bool empty() const noexcept { return count_ == 0; }

private:
    std::array<EventRecord, N> buffer_{};
    std::size_t head_{0};
    std::size_t tail_{0};
    std::size_t count_{0};
    std::size_t lost_{0};
};

}  // namespace bms