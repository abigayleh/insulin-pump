#include "core/delivery/extended_bolus.h"

#include <cmath>

namespace pump {

Status ExtendedBolusPlan::validate() const {
    if (!total.isFinite() || !std::isfinite(immediateFraction)) {
        return Error{ErrorCode::NotFinite, "Extended bolus plan is not finite"};
    }
    if (total <= Units::zero()) {
        return Error{ErrorCode::OutOfRange, "Extended bolus total must be positive"};
    }
    if (immediateFraction < 0.0 || immediateFraction > 1.0) {
        return Error{ErrorCode::OutOfRange, "Immediate fraction must be between 0 and 1"};
    }
    if (duration <= Minutes::zero()) {
        return Error{ErrorCode::OutOfRange, "Extended bolus duration must be positive"};
    }
    return ok();
}

Result<Units> ExtendedBolus::start(const ExtendedBolusPlan& plan, SimTime now) {
    if (active_) {
        return Error{ErrorCode::AlreadyInProgress, "An extended bolus is already running"};
    }

    const Status planOk = plan.validate();
    if (!planOk.isOk()) {
        return planOk.error();
    }

    const Units immediate = plan.total * plan.immediateFraction;
    extendedTotal_ = plan.total - immediate;
    extendedDelivered_ = Units::zero();
    startedAt_ = now;
    duration_ = plan.duration;
    active_ = true;

    log_.record(now, EventType::ExtendedBolusStarted, plan.total.count(), "Extended bolus started");
    return immediate;
}

Units ExtendedBolus::takeDue(SimTime now) {
    if (!active_) {
        return Units::zero();
    }

    const Minutes elapsed = now - startedAt_;
    if (elapsed <= Minutes::zero()) {
        return Units::zero();
    }

    // Linear over the duration. Computing owed-to-date and subtracting what has already been
    // accounted for — rather than accumulating per tick — means an irregular or missed tick
    // cannot drift the total away from the authorized amount.
    const double progress = elapsed >= duration_ ? 1.0
                                                 : static_cast<double>(elapsed.count()) /
                                                       static_cast<double>(duration_.count());
    const Units owedToDate = extendedTotal_ * progress;

    Units due = owedToDate - extendedDelivered_;
    if (due < Units::zero()) {
        due = Units::zero();
    }
    extendedDelivered_ += due;

    if (elapsed >= duration_) {
        active_ = false;
        log_.record(now, EventType::ExtendedBolusCompleted, extendedTotal_.count(),
                    "Extended bolus completed");
    } else if (due > Units::zero()) {
        log_.record(now, EventType::ExtendedBolusIncrement, due.count(),
                    "Extended bolus increment");
    }

    return due;
}

void ExtendedBolus::cancel(SimTime now) {
    if (!active_) {
        return;
    }
    active_ = false;
    log_.record(now, EventType::ExtendedBolusCancelled, remaining().count(),
                "Extended bolus cancelled; remainder abandoned");
}

} // namespace pump
