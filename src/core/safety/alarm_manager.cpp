#include "core/safety/alarm_manager.h"

#include <algorithm>

namespace pump {

Severity severityOf(AlarmCode code) noexcept {
    // No `default:` case — a new condition must be explicitly classified as alarm or alert.
    switch (code) {
    case AlarmCode::LowReservoir:
    case AlarmCode::LowBattery:
    case AlarmCode::CgmSignalLoss:
        return Severity::Alert;
    case AlarmCode::ReservoirEmpty:
    case AlarmCode::BatteryDepleted:
    case AlarmCode::Occlusion:
    case AlarmCode::CriticalLowGlucose:
    case AlarmCode::DeliveryFault:
        return Severity::Alarm;
    }
    // SAFETY: an unclassified condition is treated as an alarm. Fail safe, not fail open.
    return Severity::Alarm;
}

const char* describe(AlarmCode code) noexcept {
    switch (code) {
    case AlarmCode::LowReservoir:
        return "Reservoir low";
    case AlarmCode::LowBattery:
        return "Battery low";
    case AlarmCode::CgmSignalLoss:
        return "CGM signal lost";
    case AlarmCode::ReservoirEmpty:
        return "Reservoir empty";
    case AlarmCode::BatteryDepleted:
        return "Battery depleted";
    case AlarmCode::Occlusion:
        return "Occlusion detected";
    case AlarmCode::CriticalLowGlucose:
        return "Critically low glucose";
    case AlarmCode::DeliveryFault:
        return "Delivery fault";
    }
    return "Unknown condition";
}

void AlarmManager::raise(AlarmCode code, SimTime at) {
    if (isActive(code)) {
        return;
    }

    const Severity severity = severityOf(code);
    ActiveAlarm entry;
    entry.code = code;
    entry.severity = severity;
    entry.raisedAt = at;
    entry.acknowledged = false;
    active_.push_back(entry);

    log_.record(at, severity == Severity::Alarm ? EventType::AlarmRaised : EventType::AlertRaised,
                0.0, describe(code));
}

Status AlarmManager::acknowledge(AlarmCode code, SimTime at) {
    const auto it = std::find_if(active_.begin(), active_.end(),
                                 [code](const ActiveAlarm& a) { return a.code == code; });
    if (it == active_.end()) {
        return Error{ErrorCode::NotFound, "No such active condition to acknowledge"};
    }

    if (!it->acknowledged) {
        it->acknowledged = true;
        log_.record(at, EventType::AlarmAcknowledged, 0.0, describe(code));
    }
    return ok();
}

Status AlarmManager::clear(AlarmCode code, SimTime at) {
    const auto it = std::find_if(active_.begin(), active_.end(),
                                 [code](const ActiveAlarm& a) { return a.code == code; });
    if (it == active_.end()) {
        return Error{ErrorCode::NotFound, "No such active condition to clear"};
    }

    // SAFETY: an unacknowledged alarm may not be cleared, even if the underlying condition has
    // resolved. The user must see that it happened.
    if (it->severity == Severity::Alarm && !it->acknowledged) {
        return Error{ErrorCode::AlarmActive, "Alarm must be acknowledged before it can clear"};
    }

    const Severity severity = it->severity;
    active_.erase(it);
    if (severity == Severity::Alert) {
        log_.record(at, EventType::AlertCleared, 0.0, describe(code));
    }
    return ok();
}

bool AlarmManager::isActive(AlarmCode code) const noexcept {
    return find(code) != nullptr;
}

bool AlarmManager::hasUnacknowledgedAlarm() const noexcept {
    return std::any_of(active_.begin(), active_.end(), [](const ActiveAlarm& a) {
        return a.severity == Severity::Alarm && !a.acknowledged;
    });
}

bool AlarmManager::hasActiveAlarm() const noexcept {
    return std::any_of(active_.begin(), active_.end(),
                       [](const ActiveAlarm& a) { return a.severity == Severity::Alarm; });
}

const ActiveAlarm* AlarmManager::find(AlarmCode code) const noexcept {
    const auto it = std::find_if(active_.begin(), active_.end(),
                                 [code](const ActiveAlarm& a) { return a.code == code; });
    return it == active_.end() ? nullptr : &(*it);
}

} // namespace pump
