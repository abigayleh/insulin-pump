#pragma once

#include "core/time/clock.h"
#include "core/units/duration.h"
#include "core/units/quantity.h"
#include "core/util/result.h"

#include <vector>

namespace pump {

/// A rate that begins at `start` and runs until the next segment's start, or midnight.
struct BasalSegment {
    TimeOfDay start;
    UnitsPerHour rate;
};

/// A validated 24-hour basal profile.
///
/// SAFETY: a profile can only exist if it tiles [00:00, 24:00) exactly — first segment at
/// midnight, strictly increasing starts, no gaps and no overlaps. Because the invariant is
/// established in `create()` and the constructor is private, there is no such thing as a
/// half-valid profile at runtime, and `rateAt()` never has to decide what to do about a hole in
/// the schedule.
class BasalProfile {
  public:
    static Result<BasalProfile> create(std::vector<BasalSegment> segments);

    /// A flat profile at a single rate — the common starting point.
    static Result<BasalProfile> flat(UnitsPerHour rate);

    UnitsPerHour rateAt(TimeOfDay when) const;

    /// Minutes from `when` until the next rate change, or until midnight. Always positive, which
    /// is what lets the scheduler's walk terminate.
    Minutes untilNextBoundary(TimeOfDay when) const;

    Units totalDaily() const;

    const std::vector<BasalSegment>& segments() const noexcept { return segments_; }

  private:
    explicit BasalProfile(std::vector<BasalSegment> segments) noexcept
        : segments_(std::move(segments)) {}

    std::vector<BasalSegment> segments_;
};

} // namespace pump
