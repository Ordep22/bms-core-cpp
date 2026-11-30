#include "bms/CoreController.hpp"

namespace bms
{


void CoreController::start()
{
    current_->onEntry(*this);
}

void CoreController::tick(const BatteryTelemetry& sample)
{
    SafetyEvent event = monitor_.evaluate(sample);
    dispatch(event);
}

void CoreController::dispatch(SafetyEvent event)
{
    current_->handleEvent(*this, event);
}

void CoreController::transitionTo(SystemState nextState)
{
    current_->onExit(*this);
    switch (nextState) {
        case SystemState::Boot:
            current_ = &boot_;
            break;
        case SystemState::Nominal:
            current_ = &nominal_;
            break;
        case SystemState::EmergencyFailsafe:
            current_ = &failsafe_;
            break;
        default:
            break;
    }
    current_->onEntry(*this);

}

SystemState CoreController::state() const {
    return current_->getStateId();
}

void CoreController::setCharacterizationMode(bool enabled) {
    characterization_ = enabled;
}

bool CoreController::requestRearm() {

    if ((current_->getStateId() != SystemState::EmergencyFailsafe)||(!characterization_)) {
        return false;
    }else {
        transitionTo(SystemState::Boot);
        return true;
    }
}
} // namespace bms





