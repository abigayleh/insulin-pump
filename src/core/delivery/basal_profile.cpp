#include "core/delivery/basal_profile.h"

namespace pump {

Result<BasalProfile> BasalProfile::create(std::vector<BasalSegment> segments) {
    if (segments.empty()) {
        return Error{ErrorCode::InvalidBasalProfile, "Profile has no segments"};
    }
    if (segments.front().start.minutesSinceMidnight() != 0) {
        return Error{ErrorCode::InvalidBasalProfile, "Profile must begin at 00:00"};
    }

    for (std::size_t i = 0; i < segments.size(); ++i) {
        const UnitsPerHour rate = segments[i].rate;
        if (!rate.isFinite()) {
            return Error{ErrorCode::NotFinite, "Basal rate is not a finite number"};
        }
        if (rate < UnitsPerHour::zero()) {
            return Error{ErrorCode::Negative, "Basal rate is negative"};
        }
        // Strictly increasing starts rule out both gaps and overlaps in one condition.
        if (i > 0 && segments[i].start <= segments[i - 1].start) {
            return Error{ErrorCode::InvalidBasalProfile,
                         "Segments must be ordered and must not overlap"};
        }
    }

    return BasalProfile{std::move(segments)};
}

Result<BasalProfile> BasalProfile::flat(UnitsPerHour rate) {
    const auto midnight = TimeOfDay::of(0, 0);
    if (!midnight.isOk()) {
        return midnight.error();
    }
    return create({BasalSegment{midnight.value(), rate}});
}

UnitsPerHour BasalProfile::rateAt(TimeOfDay when) const {
    // The last segment whose start is at or before `when`. The invariant guarantees one exists.
    UnitsPerHour rate = segments_.front().rate;
    for (const BasalSegment& segment : segments_) {
        if (segment.start <= when) {
            rate = segment.rate;
        } else {
            break;
        }
    }
    return rate;
}

Minutes BasalProfile::untilNextBoundary(TimeOfDay when) const {
    for (const BasalSegment& segment : segments_) {
        if (segment.start > when) {
            return Minutes{segment.start.minutesSinceMidnight() - when.minutesSinceMidnight()};
        }
    }
    return Minutes{kMinutesPerDay - when.minutesSinceMidnight()};
}

Units BasalProfile::totalDaily() const {
    Units total = Units::zero();
    for (std::size_t i = 0; i < segments_.size(); ++i) {
        const std::int64_t start = segments_[i].start.minutesSinceMidnight();
        const std::int64_t end = (i + 1 < segments_.size())
                                     ? segments_[i + 1].start.minutesSinceMidnight()
                                     : kMinutesPerDay;
        total += segments_[i].rate * Minutes{end - start};
    }
    return total;
}

} // namespace pump
