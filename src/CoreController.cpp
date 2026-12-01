#include "bms/CoreController.hpp"

namespace bms
{

CoreController::CoreController(IEventSink& sink, IClock& clock, std::uint32_t deadlineMs)
    : sink_(sink), clock_(clock), deadlineMs_(deadlineMs) {}

void CoreController::start()
{
    current_->onEntry(*this);
}

void CoreController::tick(const BatteryTelemetry& sample)
{
    const std::uint32_t now = clock_.nowMs();

    // Stub de DeadlineViolation (P6): só percebe o atraso quando o ciclo
    // seguinte finalmente chega. Detectar a AUSÊNCIA de ciclos exige um
    // temporizador externo (trabalho futuro).
    if (deadlineMissed(now)) {
        dispatch(SafetyEvent::DeadlineViolation);
    }
    lastTickMs_ = now;
    hasLastTick_ = true;

    dispatch(monitor_.evaluate(sample));
}

void CoreController::dispatch(SafetyEvent event)
{
    const SystemState state = current_->getStateId();

    // Failsafe é retentivo e ignora eventos: não registrar (ver P7).
    if (event != SafetyEvent::None && state != SystemState::EmergencyFailsafe) {
        emit(EventKind::SafetyViolation, state, state, event);
    }
    current_->handleEvent(*this, event);
}

void CoreController::transitionTo(SystemState nextState)
{
    const SystemState from = current_->getStateId();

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
    emit(EventKind::StateTransition, from, current_->getStateId(), SafetyEvent::None);
    current_->onEntry(*this);
}

SystemState CoreController::state() const {
    return current_->getStateId();
}

void CoreController::setThresholds(const SafetyThresholds& thresholds) {
    monitor_.setThresholds(thresholds);
}

void CoreController::setCharacterizationMode(bool enabled) {
    characterization_ = enabled;
}

bool CoreController::requestRearm() {
    const SystemState state = current_->getStateId();

    if ((state != SystemState::EmergencyFailsafe) || (!characterization_)) {
        emit(EventKind::RearmRejected, state, state, SafetyEvent::None);
        return false;
    }

    emit(EventKind::RearmAccepted, state, SystemState::Boot, SafetyEvent::None);
    transitionTo(SystemState::Boot);
    return true;
}

bool CoreController::deadlineMissed(std::uint32_t nowMs) const {
    if ((deadlineMs_ == 0) || (!hasLastTick_) || (nowMs <= lastTickMs_)) {
        return false;
    }
    return (nowMs - lastTickMs_) > deadlineMs_;
}

void CoreController::emit(EventKind kind, SystemState from, SystemState to, SafetyEvent event) {
    EventRecord record;
    record.timestamp_ms = clock_.nowMs();
    record.kind = kind;
    record.fromState = from;
    record.toState = to;
    record.safetyEvent = event;

    // false = o buffer sobrescreveu o registro mais antigo; a perda fica
    // contada em lost() do próprio sink.
    sink_.push(record);
}

}  // namespace bms
