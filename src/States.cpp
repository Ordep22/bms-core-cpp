#include "bms/States.hpp"
#include "bms/CoreController.hpp"

namespace  bms
{
    void BootState::onEntry(CoreController&) {}

    void BootState::handleEvent(CoreController &context, SafetyEvent event) {
        if (event == SafetyEvent::None) {
            context.transitionTo(SystemState::Nominal);
        }else {
            context.transitionTo(SystemState::EmergencyFailsafe);
        }
    }

    void BootState::onExit(CoreController&) {}

    SystemState BootState::getStateId() const { return SystemState::Boot; }

    // ======================= NominalState =======================
    void NominalState::onEntry(CoreController&) {}

    void NominalState::handleEvent(CoreController &context, SafetyEvent event) {
        if (event != SafetyEvent::None) {
            context.transitionTo(SystemState::EmergencyFailsafe);
        }
    }

    void NominalState::onExit(CoreController&) {}

    SystemState NominalState::getStateId() const {
        return SystemState::Nominal;
    }

    // ======================= FailsafeState =======================
    void FailsafeState::onEntry(CoreController&) {}

    void FailsafeState::handleEvent(CoreController&, SafetyEvent) {
        //Preciso explicar essa decisão na apresentação final.
        //Mas talvez seja possível devolver o próprio estado EmergencyFailsafe
    }

    void FailsafeState::onExit(CoreController&) {}

    SystemState FailsafeState::getStateId() const {
        return SystemState::EmergencyFailsafe;
    }


}

