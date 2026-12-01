#include "bms/FileEventWriter.hpp"

#include <utility>  // std::move

namespace bms {

namespace {

const char* toText(EventKind kind) {
    switch (kind) {
        case EventKind::StateTransition: return "StateTransition";
        case EventKind::SafetyViolation: return "SafetyViolation";
        case EventKind::RearmAccepted:   return "RearmAccepted";
        case EventKind::RearmRejected:   return "RearmRejected";
    }
    return "?";
}

const char* toText(SystemState state) {
    switch (state) {
        case SystemState::Boot:              return "Boot";
        case SystemState::Nominal:           return "Nominal";
        case SystemState::EmergencyFailsafe: return "EmergencyFailsafe";
    }
    return "?";
}

const char* toText(SafetyEvent event) {
    switch (event) {
        case SafetyEvent::None:              return "None";
        case SafetyEvent::OverVoltage:       return "OverVoltage";
        case SafetyEvent::UnderVoltage:      return "UnderVoltage";
        case SafetyEvent::OverCurrent:       return "OverCurrent";
        case SafetyEvent::ThermalRunaway:    return "ThermalRunaway";
        case SafetyEvent::DeadlineViolation: return "DeadlineViolation";
    }
    return "?";
}

}  // namespace

FileEventWriter::FileEventWriter(std::string path) : path_(std::move(path)) {}

bool FileEventWriter::open() {
    out_.open(path_, std::ios::out | std::ios::trunc);
    if (!out_.is_open()) {
        return false;
    }
    out_ << "# t | tipo | de -> para | evento\n";
    return static_cast<bool>(out_);
}

bool FileEventWriter::isOpen() const {
    return out_.is_open();
}

bool FileEventWriter::write(const EventRecord& record) {
    if (!out_.is_open()) {
        return false;
    }
    out_ << "t=" << record.timestamp_ms << "ms | "
         << toText(record.kind) << " | "
         << toText(record.fromState) << " -> " << toText(record.toState) << " | "
         << toText(record.safetyEvent) << '\n';
    return static_cast<bool>(out_);
}

void FileEventWriter::writeLostSummary(std::size_t lost) {
    if (out_.is_open() && lost > 0) {
        out_ << "# AVISO: " << lost << " evento(s) sobrescrito(s) no buffer circular\n";
        out_.flush();
    }
}

}  // namespace bms
