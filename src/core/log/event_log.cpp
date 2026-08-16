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

const char* describeSource(EventType type) noexcept {
    // No `default:` case — a new EventType must be attributed to a collaborator before this
    // compiles.
    switch (type) {
    case EventType::PumpStarted:
        return "System";
    case EventType::ModeChanged:
        return "PumpStateMachine";
    case EventType::BolusRequested:
        return "User";
    case EventType::BolusAuthorized:
    case EventType::BolusRejected:
    case EventType::BasalAuthorized:
        return "SafetyMonitor";
    case EventType::BolusDelivered:
    case EventType::BasalDelivered:
        return "Motor";
    case EventType::ExtendedBolusStarted:
    case EventType::ExtendedBolusIncrement:
    case EventType::ExtendedBolusCompleted:
    case EventType::ExtendedBolusCancelled:
        return "ExtendedBolus";
    case EventType::BasalRateChanged:
        return "BasalScheduler";
    case EventType::AlarmRaised:
    case EventType::AlarmAcknowledged:
    case EventType::AlertRaised:
    case EventType::AlertCleared:
        return "AlarmManager";
    case EventType::ReservoirFilled:
        return "Reservoir";
    case EventType::CgmReading:
        return "CGMLink";
    }
    return "Unknown";
}

const char* describeOutcome(EventType type) noexcept {
    switch (type) {
    case EventType::PumpStarted:
    case EventType::ExtendedBolusStarted:
        return "STARTED";
    case EventType::ModeChanged:
    case EventType::BasalRateChanged:
        return "APPLIED";
    case EventType::BolusRequested:
        return "REQUESTED";
    case EventType::BolusAuthorized:
    case EventType::BasalAuthorized:
        return "PASS";
    case EventType::BolusRejected:
        return "REJECTED";
    case EventType::BolusDelivered:
    case EventType::BasalDelivered:
    case EventType::ExtendedBolusIncrement:
        return "DELIVERED";
    case EventType::ExtendedBolusCompleted:
        return "COMPLETE";
    case EventType::ExtendedBolusCancelled:
        return "CANCELLED";
    case EventType::AlarmRaised:
        return "ALARM";
    case EventType::AlarmAcknowledged:
        return "ACKED";
    case EventType::AlertRaised:
        return "ACTIVE";
    case EventType::AlertCleared:
        return "CLEARED";
    case EventType::ReservoirFilled:
    case EventType::CgmReading:
        return "OK";
    }
    return "UNKNOWN";
}

EventTone toneOf(EventType type) noexcept {
    switch (type) {
    case EventType::BolusRejected:
    case EventType::AlarmRaised:
        return EventTone::Alarm;
    case EventType::AlertRaised:
    case EventType::AlarmAcknowledged:
    case EventType::ExtendedBolusCancelled:
        return EventTone::Alert;
    case EventType::BolusAuthorized:
    case EventType::BasalAuthorized:
    case EventType::BolusDelivered:
    case EventType::BasalDelivered:
    case EventType::ExtendedBolusIncrement:
    case EventType::ExtendedBolusCompleted:
    case EventType::AlertCleared:
        return EventTone::Good;
    case EventType::PumpStarted:
    case EventType::ModeChanged:
    case EventType::BolusRequested:
    case EventType::ExtendedBolusStarted:
    case EventType::BasalRateChanged:
    case EventType::ReservoirFilled:
    case EventType::CgmReading:
        return EventTone::Neutral;
    }
    return EventTone::Neutral;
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
