#include "core/log/event_log.h"

namespace pump {

const char* describe(EventType type) noexcept {
    // No `default:` case — a new EventType must be named before this compiles.
    switch (type) {
    case EventType::PumpStarted:
        return "Pump started";
    case EventType::ModeChanged:
        return "Mode changed";
    case EventType::BolusRequested:
        return "Bolus requested";
    case EventType::BolusAuthorized:
        return "Bolus authorized";
    case EventType::BolusRejected:
        return "Bolus rejected";
    case EventType::BolusDelivered:
        return "Bolus delivered";
    case EventType::ExtendedBolusStarted:
        return "Extended bolus started";
    case EventType::ExtendedBolusIncrement:
        return "Extended bolus increment";
    case EventType::ExtendedBolusCompleted:
        return "Extended bolus completed";
    case EventType::ExtendedBolusCancelled:
        return "Extended bolus cancelled";
    case EventType::BasalAuthorized:
        return "Basal authorized";
    case EventType::BasalDelivered:
        return "Basal delivered";
    case EventType::BasalRateChanged:
        return "Basal rate changed";
    case EventType::AlarmRaised:
        return "Alarm raised";
    case EventType::AlarmAcknowledged:
        return "Alarm acknowledged";
    case EventType::AlertRaised:
        return "Alert raised";
    case EventType::AlertCleared:
        return "Alert cleared";
    case EventType::ReservoirFilled:
        return "Reservoir filled";
    case EventType::CgmReading:
        return "CGM reading";
    }
    return "Unknown event";
}

std::size_t EventLog::countOf(EventType type) const noexcept {
    std::size_t n = 0;
    for (const EventRecord& r : records_) {
        if (r.type == type) {
            ++n;
        }
    }
    return n;
}

const EventRecord* EventLog::lastOf(EventType type) const noexcept {
    for (auto it = records_.rbegin(); it != records_.rend(); ++it) {
        if (it->type == type) {
            return &(*it);
        }
    }
    return nullptr;
}

} // namespace pump
