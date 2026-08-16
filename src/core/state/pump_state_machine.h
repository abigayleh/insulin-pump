#pragma once

#include "core/log/event_log.h"
#include "core/time/clock.h"
#include "core/util/result.h"

namespace pump {

enum class Mode {
    Startup,           ///< Power-on self test; no delivery.
    Manual,            ///< User-directed basal and bolus.
    AutomatedDelivery, ///< Closed loop modulates basal.
    Suspended,         ///< No insulin is delivered.
};

const char* describe(Mode mode) noexcept;

enum class ModeEvent {
    SelfTestPassed,
    SelfTestFailed,
    UserSelectedManual,
    UserSelectedAutomated,
    UserSuspended,
    UserResumed,
    AlarmRaised,
    AllAlarmsAcknowledged,
};

const char* describe(ModeEvent event) noexcept;

/// The pump's operating mode and the total set of transitions between modes.
///
/// SAFETY: dispatch is an exhaustive `switch` over both `Mode` and `ModeEvent` with no
/// `default:` case anywhere, compiled with `-Wswitch-enum -Werror`. Adding a mode or an event
/// therefore fails to build until every site handles it — an unhandled state cannot reach a
/// shipping binary.
///
/// SAFETY: `AlarmRaised` drives the machine to `Suspended` from *every* mode, and clears no
/// latch on the way. Delivery never resumes on its own: acknowledging the alarm does not leave
/// Suspended, because a user who silences an alarm has not necessarily made the pump safe. Only
/// an explicit `UserResumed` restarts therapy, and only once nothing is latched.
class PumpStateMachine {
  public:
    explicit PumpStateMachine(IEventSink& log) noexcept : log_(log) {}

    Mode mode() const noexcept { return mode_; }

    /// True only in Manual and AutomatedDelivery. The safety monitor consults this before
    /// authorizing anything.
    bool deliveryPermitted() const noexcept;

    bool alarmLatched() const noexcept { return alarmLatched_; }

    /// Applies an event. Returns the new mode, or why the transition was refused.
    Result<Mode> handle(ModeEvent event, SimTime at);

  private:
    // The first three are pure functions of the event; only the suspended case consults state.
    static Result<Mode> nextFromStartup(ModeEvent event);
    static Result<Mode> nextFromManual(ModeEvent event);
    static Result<Mode> nextFromAutomated(ModeEvent event);
    Result<Mode> nextFromSuspended(ModeEvent event) const;

    IEventSink& log_;
    Mode mode_ = Mode::Startup;

    /// Mode to return to on resume — remembers whether the user was in manual or closed loop
    /// when delivery stopped.
    Mode resumeTo_ = Mode::Manual;

    /// Set by AlarmRaised, cleared only by AllAlarmsAcknowledged. Blocks resume while set.
    bool alarmLatched_ = false;
};

} // namespace pump
