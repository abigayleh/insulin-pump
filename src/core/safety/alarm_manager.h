#pragma once

#include "core/log/event_log.h"
#include "core/time/clock.h"
#include "core/util/result.h"

#include <vector>

namespace pump {

/// Alarms and alerts are different things and are deliberately not collapsed into one concept.
///
/// An **alarm** signals a condition that stops therapy being delivered safely. It latches, it
/// requires explicit user acknowledgement, and it forces the pump to suspend.
/// An **alert** is advisory: it informs, it self-clears when the condition resolves, and it never
/// interrupts delivery.
enum class Severity { Alert, Alarm };

enum class AlarmCode {
    // Alerts — advisory, non-interrupting.
    LowReservoir,
    LowBattery,
    CgmSignalLoss,

    // Alarms — latching, acknowledgement required, delivery suspended.
    ReservoirEmpty,
    BatteryDepleted,
    Occlusion,
    CriticalLowGlucose,
    DeliveryFault,
};

Severity severityOf(AlarmCode code) noexcept;

const char* describe(AlarmCode code) noexcept;

struct ActiveAlarm {
    AlarmCode code = AlarmCode::LowReservoir;
    Severity severity = Severity::Alert;
    SimTime raisedAt;
    bool acknowledged = false;
};

/// Owns the set of currently active conditions.
///
/// SAFETY: an unacknowledged alarm is a latch. Nothing here can silently drop one — `clear()`
/// refuses to remove an alarm that the user has not acknowledged, so a transient fault cannot
/// erase its own evidence and quietly re-enable delivery.
class AlarmManager {
  public:
    explicit AlarmManager(IEventSink& log) noexcept : log_(log) {}

    /// Raising an already-active condition is a no-op — conditions do not stack or re-notify.
    void raise(AlarmCode code, SimTime at);

    Status acknowledge(AlarmCode code, SimTime at);

    /// Remove a resolved condition. Alerts clear freely; an alarm must be acknowledged first.
    Status clear(AlarmCode code, SimTime at);

    bool isActive(AlarmCode code) const noexcept;

    /// True while any alarm (not alert) is awaiting acknowledgement. This is the condition that
    /// holds the pump in Suspended.
    bool hasUnacknowledgedAlarm() const noexcept;

    bool hasActiveAlarm() const noexcept;

    const std::vector<ActiveAlarm>& active() const noexcept { return active_; }

  private:
    const ActiveAlarm* find(AlarmCode code) const noexcept;

    IEventSink& log_;
    std::vector<ActiveAlarm> active_;
};

} // namespace pump
