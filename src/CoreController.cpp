// =====================================================================
// state_demo.cpp: padrão State aplicado ao CoreController do BMS
// ---------------------------------------------------------------------
// Compilar (as mesmas flags de aviso do projeto; -fno-exceptions e
// -fno-rtti valem para o core, Req. 8):
//   g++ -std=c++17 -Wall -Wextra -Wpedantic -fno-exceptions -fno-rtti
//       state_demo.cpp -o state_demo   (tudo em uma linha)
//
// Papéis do padrão:
//   Context        -> CoreController
//   State          -> IState
//   ConcreteState  -> BootState, NominalState, FailsafeState
//
// Decisões de projeto (Req. 3 e Req. 8):
//   - Os estados são MEMBROS do contexto: sem new e sem delete.
//   - Transições só por eventos enumerados (SafetyEvent).
//   - Failsafe é retentivo: só sai por rearme explícito, e apenas em
//     modo de caracterização.
// =====================================================================
#include "bms\CoreController.hpp"

namespace bms
{
    
    // ---------------------------------------------------------------------
// Context: guarda o estado atual e DELEGA o comportamento a ele
// ---------------------------------------------------------------------
void CoreController::start()
{
    // TODO: chamar onEntry() do estado atual, passando *this.
    onEntry(*this);
}

void tick(const BatteryTelemetry& sample)
{
    // TODO (2 linhas):
    //   1) event = monitor_.evaluate(sample);
    //   2) dispatch(event);
    // PERGUNTA: por que o tick() não decide nada sobre o evento?


}

void CoreController::dispatch(SafetyEvent event)
{
    // TODO: delegar ao estado atual:  current_->handleEvent(*this, event);
    // Esta é a "delegação" do padrão State: o Context não tem if/else
    // sobre o estado

}

void transitionTo(SytemState nextSate)
{

    // TODO, nesta ORDEM:
    //   1) current_->onExit(*this);
    //   2) trocar current_ para &boot_, &nominal_ ou &failsafe_
    //      (um switch sobre 'next'; pense no que fazer no default)
    //   3) current_->onEntry(*this);
    // PERGUNTA: o que quebraria se a ordem fosse 2, 1, 3?

}

SystemState CoreController::state() const { return current_->getStateId(); }

void CoreController::setCharacterizationMode(bool enabled) { characterization_ = enabled; }

bool CoreController::requestRearm() {
    // TODO (P3). Recuse (return false) se:
    //   - o estado atual não for EmergencyFailsafe; OU
    //   - a caracterização estiver desligada.
    // Caso contrário: transitionTo(SystemState::Boot) e return true.
    return false;
}


//// ---------------------------------------------------------------------
//// Comportamento de cada estado: está TODO dentro da sua própria classe
//// ---------------------------------------------------------------------
//void BootState::onEntry(CoreController&) {
//    std::puts("  [Boot] autoteste (POST) em andamento");
//}
//void BootState::handleEvent(CoreController& ctx, SafetyEvent ev) {
//    if (ev == SafetyEvent::None) {
//        ctx.transitionTo(SystemState::Nominal);            // autoteste ok
//    } else {
//        ctx.transitionTo(SystemState::EmergencyFailsafe);  // falha no autoteste
//    }
//}
//void BootState::onExit(CoreController&) {}
//
//void NominalState::onEntry(CoreController&) {
//    std::puts("  [Nominal] supervisão ativa");
//}
//void NominalState::handleEvent(CoreController& ctx, SafetyEvent ev) {
//    if (ev != SafetyEvent::None) {
//        ctx.transitionTo(SystemState::EmergencyFailsafe);
//    }
//}
//void NominalState::onExit(CoreController&) {}
//
//void FailsafeState::onEntry(CoreController&) {
//    std::puts("  [Failsafe] saída de segurança ACIONADA");
//}
//void FailsafeState::handleEvent(CoreController&, SafetyEvent ev) {
//    // Retentivo: nenhum evento tira o sistema daqui.
//    if (ev != SafetyEvent::None) {
//        std::printf("  [Failsafe] %s ignorado (retentivo)\n", toString(ev));
//    }
//}
//void FailsafeState::onExit(CoreController&) {
//    std::puts("  [Failsafe] saída de segurança liberada");
//}

} // namespace bms





