#pragma once

#include "core/log/event_log.h"
#include "core/time/clock.h"
#include "core/units/duration.h"
#include "core/units/quantity.h"
#include "core/util/result.h"

namespace pump {

/// A bolus split between an immediate portion and a portion spread over a duration.
struct ExtendedBolusPlan {
    Units total;
    double immediateFraction = 0.5; ///< Share delivered at once, in [0, 1].
    Minutes duration{120};          ///< Span over which the remainder is spread.

    Status validate() const;
};

/// Tracks one extended bolus and reports what is owed at each tick.
///
/// The class computes amounts; it never delivers. Each increment returned by `takeDue()` still
/// has to be authorized by the safety monitor like any other dose, so the hourly and daily
/// ceilings apply to an extended bolus exactly as they do to a discrete one.
///
/// SAFETY: an extended bolus does not survive a suspension. `cancel()` abandons the undelivered
/// remainder rather than resuming it later. A user who suspended the pump — or an alarm that
/// suspended it for them — has not agreed to insulin arriving afterwards from a dose they may
/// have forgotten was running.
class ExtendedBolus {
  public:
    explicit ExtendedBolus(IEventSink& log) noexcept : log_(log) {}

    /// Begins the plan and returns the immediate portion for the caller to authorize.
    Result<Units> start(const ExtendedBolusPlan& plan, SimTime now);

    bool isActive() const noexcept { return active_; }

    /// Insulin owed since the last call, based on elapsed time. Advances internal accounting, so
    /// each increment is returned exactly once.
    Units takeDue(SimTime now);

    /// Undelivered remainder of the extended portion.
    Units remaining() const noexcept { return extendedTotal_ - extendedDelivered_; }

    Units extendedTotal() const noexcept { return extendedTotal_; }

    SimTime startedAt() const noexcept { return startedAt_; }

    SimTime endsAt() const noexcept { return startedAt_ + duration_; }

    void cancel(SimTime now);

  private:
    IEventSink& log_;
    bool active_ = false;
    Units extendedTotal_;
    Units extendedDelivered_;
    SimTime startedAt_;
    Minutes duration_{0};
};

} // namespace pump
