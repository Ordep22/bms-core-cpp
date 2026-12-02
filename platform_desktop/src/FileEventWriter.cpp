#include "bms/FileEventWriter.hpp"

#include <iomanip>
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

// ms -> "segundos.milissegundos" só com inteiros (1005844 -> "1005.844s").
void writeSeconds(std::ostream& os, std::uint32_t ms) {
    os << (ms / 1000) << '.'
       << std::setw(3) << std::setfill('0') << (ms % 1000) << 's'
       << std::setfill(' ');
}

}  // namespace

FileEventWriter::FileEventWriter(std::string path) : path_(std::move(path)) {}

bool FileEventWriter::open() {
    out_.open(path_, std::ios::out | std::ios::trunc);
    if (!out_.is_open()) {
        return false;
    }
    out_ << "# t[s] | tipo | de -> para | evento | amostra avaliada (SafetyViolation): V[V] I[A] T[C]\n"
         << "# t = coluna Time do CSV (segundos). V, I e T em float: ~7 digitos significativos.\n";
    return static_cast<bool>(out_);
}

bool FileEventWriter::isOpen() const {
    return out_.is_open();
}

bool FileEventWriter::write(const EventRecord& record) {
    if (!out_.is_open()) {
        return false;
    }
    out_ << "t=";
    writeSeconds(out_, record.timestamp_ms);
    out_ << " | " << toText(record.kind) << " | "
         << toText(record.fromState) << " -> " << toText(record.toState) << " | "
         << toText(record.safetyEvent);
    if (record.kind == EventKind::SafetyViolation) {
        out_ << " | V=" << record.voltage_v
             << " I=" << record.current_a
             << " T=" << record.temperature_c;
    }
    out_ << '\n';
    return static_cast<bool>(out_);
}

void FileEventWriter::writeNote(const std::string& text) {
    if (out_.is_open()) {
        out_ << "# " << text << '\n';
    }
}

void FileEventWriter::writeLostSummary(std::size_t lost) {
    if (out_.is_open() && lost > 0) {
        out_ << "# AVISO: " << lost << " evento(s) sobrescrito(s) no buffer circular\n";
        out_.flush();
    }
}

}  // namespace bms
