#pragma once

#include "core/time/clock.h"
#include "core/units/duration.h"
#include "core/units/quantity.h"
#include "core/util/result.h"

#include <cstddef>
#include <vector>

namespace pump {

/// Shape of the insulin decay curve.
///
/// This is the exponential activity model used throughout the open-source automated-insulin-
/// delivery literature: a two-parameter curve fitted to the duration of insulin action (DIA) and
/// the time of peak activity. It is smooth, strictly decreasing, and reaches exactly zero at the
/// duration, which matters because the tracker relies on doses actually retiring.
class InsulinModel {
  public:
    /// Requires 0 < peak < duration / 2; outside that range the curve is not well defined.
    static Result<InsulinModel> create(Minutes duration, Minutes peak);

    /// A commonly used rapid-acting parameterisation: 5 h duration, 75 min peak.
    static InsulinModel rapidActing();

    Minutes duration() const noexcept { return duration_; }

    Minutes peak() const noexcept { return peak_; }

    /// Proportion of a dose still active `elapsed` after delivery, in [0, 1].
    /// Clamped at both ends: 1.0 at or before delivery, exactly 0.0 at or after the duration.
    double remainingFraction(Minutes elapsed) const noexcept;

  private:
    InsulinModel(Minutes duration, Minutes peak, double tau, double a, double s) noexcept
        : duration_(duration), peak_(peak), tau_(tau), a_(a), s_(s) {}

    Minutes duration_;
    Minutes peak_;
    double tau_;
    double a_;
    double s_;
};

struct BolusRecord {
    SimTime at;
    Units amount;
};

/// Insulin on board: the still-active portion of prior doses.
///
/// SAFETY: every correction bolus must subtract IOB. Without it, repeated corrections stack and
/// the total delivered far exceeds what any single dose would have been. This is the single most
/// consequential calculation in the codebase.
class IOBTracker {
  public:
    explicit IOBTracker(const InsulinModel& model) noexcept : model_(model) {}

    /// Records a delivered dose. Non-finite, negative, and zero doses are ignored rather than
    /// stored — they cannot contribute to IOB, and keeping them would only grow the vector.
    void add(SimTime at, Units amount);

    Units iobAt(SimTime now) const;

    /// Drops fully decayed doses. Purely a housekeeping call — it never changes `iobAt()`.
    void prune(SimTime now);

    std::size_t activeDoses() const noexcept { return doses_.size(); }

    const InsulinModel& model() const noexcept { return model_; }

    void clear() noexcept { doses_.clear(); }

  private:
    InsulinModel model_;
    std::vector<BolusRecord> doses_;
};

} // namespace pump
