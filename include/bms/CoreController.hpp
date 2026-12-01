#pragma once

#include <cstdint>

#include "bms/IClock.hpp"
#include "bms/IEventSink.hpp"
#include "bms/IState.hpp"
#include "bms/SafetyMonitor.hpp"
#include "bms/States.hpp"
#include "bms/Types.hpp"

namespace bms {

// Papel "Context" do padrão State. Núcleo dos Req. 3 e 5.
//
// Responsabilidades:
//   - guardar o estado atual e DELEGAR o evento a ele;
//   - executar a troca de estado (onExit -> troca -> onEntry);
//   - ser dono do SafetyMonitor e dos três estados;
//   - registrar a auditoria no IEventSink injetado (Req. 5);
//   - vigiar o prazo entre ciclos com o IClock injetado (P6).
//
// Req. 8: nada aqui usa new. Sink e relógio entram por REFERÊNCIA no
//         construtor (injeção): o controlador não é dono deles, e eles
//         precisam viver mais que ele.
//
// Registro de auditoria (uma push() por fato, custo constante):
//   - SafetyViolation: evento != None chegando em estado que o trata.
//     Em EmergencyFailsafe (retentivo) o evento é ignorado e NÃO é
//     registrado, para a repetição de violações não apagar do buffer a
//     transição que levou ao Failsafe (P7).
//   - StateTransition em toda troca de estado.
//   - RearmAccepted / RearmRejected em todo pedido de rearme.
class CoreController
{
    public:
        // deadlineMs: intervalo máximo aceito entre dois tick(); 0 desliga a
        // checagem de prazo.
        CoreController(IEventSink& sink, IClock& clock, std::uint32_t deadlineMs = 0);

        // Os estados e current_ apontam para membros deste objeto: copiar
        // deixaria o destino apontando para o original.
        CoreController(const CoreController&) = delete;
        CoreController& operator=(const CoreController&) = delete;

        // Entra do estado inicial (chama o onEntry do Boot)
        void start();

        // UM ciclo: confere o prazo, o monitor classifica a amostra e o
        // estado atual decide. Tempo constante, sem alocação (Req. 8).
        void tick(const BatteryTelemetry& sample);

        // Entrega um evento direto ao estado atual, sem passar pelo monitor.
        // Existe para o tick() usar e para os TESTES da máquina de estados
        // não dependerem de valores de tensão/corrente.
        void dispatch(SafetyEvent event);

        // Chamado pelos ESTADOS para pedir a troca.
        void transitionTo(SystemState nextState);

        SystemState state() const;

        // Limites do monitor. Valem a partir da próxima amostra.
        void setThresholds(const SafetyThresholds& thresholds);

        // Modo de caracterização (bancada). Só nele o rearme é aceito (P3)
        void setCharacterizationMode(bool enabled);

        // Rearme explícito (P3). Devolve true se foi ACEITO.
        // Aceito somente se: estado atual é EmergencyFailsafe E
        // caracterização ligada. Destino: Boot.
        bool requestRearm();

    private:
        // Prazo estourado: passou mais que deadlineMs_ desde o tick anterior.
        // Compara os instantes ANTES de subtrair (uint32_t, sem sinal).
        bool deadlineMissed(std::uint32_t nowMs) const;

        // Monta o registro com o instante do relógio e deposita no sink.
        void emit(EventKind kind, SystemState from, SystemState to, SafetyEvent event);

        IEventSink& sink_;
        IClock& clock_;
        std::uint32_t deadlineMs_;
        std::uint32_t lastTickMs_{0};
        bool hasLastTick_{false};

        SafetyMonitor monitor_{};
        BootState  boot_{};
        NominalState nominal_{};
        FailsafeState failsafe_{};
        IState* current_{&boot_};
        bool characterization_{false};
};

}  // namespace bms
