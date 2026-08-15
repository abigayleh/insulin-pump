#include "core/state/pump_state_machine.h"

namespace pump {

const char* describe(Mode mode) noexcept {
    switch (mode) {
    case Mode::Startup:
        return "Startup";
    case Mode::Manual:
        return "Manual";
    case Mode::AutomatedDelivery:
        return "Automated delivery";
    case Mode::Suspended:
        return "Suspended";
    }
    return "Unknown mode";
}

const char* describe(ModeEvent event) noexcept {
    switch (event) {
    case ModeEvent::SelfTestPassed:
        return "Self test passed";
    case ModeEvent::SelfTestFailed:
        return "Self test failed";
    case ModeEvent::UserSelectedManual:
        return "User selected manual mode";
    case ModeEvent::UserSelectedAutomated:
        return "User selected automated delivery";
    case ModeEvent::UserSuspended:
        return "User suspended delivery";
    case ModeEvent::UserResumed:
        return "User resumed delivery";
    case ModeEvent::AlarmRaised:
        return "Alarm raised";
    case ModeEvent::AllAlarmsAcknowledged:
        return "All alarms acknowledged";
    }
    return "Unknown event";
}

bool PumpStateMachine::deliveryPermitted() const noexcept {
    switch (mode_) {
    case Mode::Manual:
    case Mode::AutomatedDelivery:
        return true;
    case Mode::Startup:
    case Mode::Suspended:
        return false;
    }
    // SAFETY: an unrecognised mode does not deliver insulin.
    return false;
}

Result<Mode> PumpStateMachine::nextFromStartup(ModeEvent event) const {
    switch (event) {
    case ModeEvent::SelfTestPassed:
        return Mode::Manual;
    case ModeEvent::SelfTestFailed:
        return Mode::Suspended;
    case ModeEvent::AlarmRaised:
        return Mode::Suspended;
    // Nothing else is meaningful before the self test has completed.
    case ModeEvent::UserSelectedManual:
    case ModeEvent::UserSelectedAutomated:
    case ModeEvent::UserSuspended:
    case ModeEvent::UserResumed:
    case ModeEvent::AllAlarmsAcknowledged:
        return Error{ErrorCode::InvalidTransition, "Pump has not completed its self test"};
    }
    return Error{ErrorCode::InvalidTransition};
}

Result<Mode> PumpStateMachine::nextFromManual(ModeEvent event) const {
    switch (event) {
    case ModeEvent::UserSelectedAutomated:
        return Mode::AutomatedDelivery;
    case ModeEvent::UserSelectedManual:
        return Mode::Manual; // Idempotent.
    case ModeEvent::UserSuspended:
    case ModeEvent::AlarmRaised:
        return Mode::Suspended;
    case ModeEvent::UserResumed:
        return Error{ErrorCode::InvalidTransition, "Delivery is already running"};
    case ModeEvent::SelfTestPassed:
    case ModeEvent::SelfTestFailed:
        return Error{ErrorCode::InvalidTransition, "Self test has already completed"};
    case ModeEvent::AllAlarmsAcknowledged:
        return Mode::Manual; // No alarm is latched while delivering; nothing to do.
    }
    return Error{ErrorCode::InvalidTransition};
}

Result<Mode> PumpStateMachine::nextFromAutomated(ModeEvent event) const {
    switch (event) {
    case ModeEvent::UserSelectedManual:
        return Mode::Manual;
    case ModeEvent::UserSelectedAutomated:
        return Mode::AutomatedDelivery; // Idempotent.
    case ModeEvent::UserSuspended:
    case ModeEvent::AlarmRaised:
        return Mode::Suspended;
    case ModeEvent::UserResumed:
        return Error{ErrorCode::InvalidTransition, "Delivery is already running"};
    case ModeEvent::SelfTestPassed:
    case ModeEvent::SelfTestFailed:
        return Error{ErrorCode::InvalidTransition, "Self test has already completed"};
    case ModeEvent::AllAlarmsAcknowledged:
        return Mode::AutomatedDelivery;
    }
    return Error{ErrorCode::InvalidTransition};
}

Result<Mode> PumpStateMachine::nextFromSuspended(ModeEvent event) const {
    switch (event) {
    case ModeEvent::UserResumed:
        // SAFETY: acknowledging an alarm is not the same as fixing it. Resume is refused while
        // anything is latched.
        if (alarmLatched_) {
            return Error{ErrorCode::AlarmActive, "Acknowledge the active alarm before resuming"};
        }
        return resumeTo_;
    case ModeEvent::AllAlarmsAcknowledged:
        // Clears the latch but deliberately stays suspended — resuming is a separate, explicit
        // user action.
        return Mode::Suspended;
    case ModeEvent::AlarmRaised:
        return Mode::Suspended;
    case ModeEvent::UserSuspended:
        return Mode::Suspended; // Idempotent.
    case ModeEvent::UserSelectedManual:
    case ModeEvent::UserSelectedAutomated:
        // Choosing a mode while suspended selects where resume will land, but does not itself
        // restart delivery.
        return Mode::Suspended;
    case ModeEvent::SelfTestPassed:
    case ModeEvent::SelfTestFailed:
        return Error{ErrorCode::InvalidTransition, "Self test has already completed"};
    }
    return Error{ErrorCode::InvalidTransition};
}

Result<Mode> PumpStateMachine::handle(ModeEvent event, SimTime at) {
    Result<Mode> next = Error{ErrorCode::InvalidTransition};

    switch (mode_) {
    case Mode::Startup:
        next = nextFromStartup(event);
        break;
    case Mode::Manual:
        next = nextFromManual(event);
        break;
    case Mode::AutomatedDelivery:
        next = nextFromAutomated(event);
        break;
    case Mode::Suspended:
        next = nextFromSuspended(event);
        break;
    }

    if (!next.isOk()) {
        return next;
    }

    // Latch bookkeeping is independent of which mode we were in.
    switch (event) {
    case ModeEvent::AlarmRaised:
        alarmLatched_ = true;
        break;
    case ModeEvent::AllAlarmsAcknowledged:
        alarmLatched_ = false;
        break;
    case ModeEvent::SelfTestPassed:
    case ModeEvent::SelfTestFailed:
    case ModeEvent::UserSelectedManual:
    case ModeEvent::UserSelectedAutomated:
    case ModeEvent::UserSuspended:
    case ModeEvent::UserResumed:
        break;
    }

    // Remember where to return to, but only from a mode that was actually delivering.
    const Mode target = next.value();
    if (target == Mode::Suspended && deliveryPermitted()) {
        resumeTo_ = mode_;
    }
    // While suspended, an explicit mode selection re-points the resume target.
    if (mode_ == Mode::Suspended && target == Mode::Suspended) {
        if (event == ModeEvent::UserSelectedManual) {
            resumeTo_ = Mode::Manual;
        } else if (event == ModeEvent::UserSelectedAutomated) {
            resumeTo_ = Mode::AutomatedDelivery;
        }
    }

    if (target != mode_) {
        mode_ = target;
        log_.record(at, EventType::ModeChanged, 0.0, describe(target));
    }
    return next;
}

} // namespace pump
