#pragma once

#include "core/units/duration.h"
#include "core/util/result.h"

#include <cstdint>

namespace pump {

constexpr std::int64_t kMinutesPerDay = 24 * 60;

/// A point in simulated time, in whole minutes since the simulation epoch (midnight, day 0).
///
/// There is no relationship to wall-clock time. `core` never reads the system clock; time is
/// injected through IClock so that every scenario replays identically.
class SimTime {
  public:
    constexpr SimTime() noexcept = default;

    explicit constexpr SimTime(std::int64_t minutesSinceEpoch) noexcept
        : value_(minutesSinceEpoch) {}

    constexpr std::int64_t minutesSinceEpoch() const noexcept { return value_; }

    constexpr SimTime operator+(Minutes span) const noexcept {
        return SimTime{value_ + span.count()};
    }

    constexpr SimTime operator-(Minutes span) const noexcept {
        return SimTime{value_ - span.count()};
    }

    constexpr Minutes operator-(SimTime rhs) const noexcept { return Minutes{value_ - rhs.value_}; }

    friend constexpr bool operator==(SimTime a, SimTime b) noexcept { return a.value_ == b.value_; }

    friend constexpr bool operator!=(SimTime a, SimTime b) noexcept { return !(a == b); }

    friend constexpr bool operator<(SimTime a, SimTime b) noexcept { return a.value_ < b.value_; }

    friend constexpr bool operator>(SimTime a, SimTime b) noexcept { return b < a; }

    friend constexpr bool operator<=(SimTime a, SimTime b) noexcept { return !(b < a); }

    friend constexpr bool operator>=(SimTime a, SimTime b) noexcept { return !(a < b); }

  private:
    std::int64_t value_ = 0;
};

/// Minutes since midnight, always in [0, 1440).
class TimeOfDay {
  public:
    constexpr TimeOfDay() noexcept = default;

    static Result<TimeOfDay> of(std::int64_t hour, std::int64_t minute) noexcept {
        if (hour < 0 || hour > 23 || minute < 0 || minute > 59) {
            return Error{ErrorCode::OutOfRange, "Time of day must be 00:00 to 23:59"};
        }
        return TimeOfDay{hour * 60 + minute};
    }

    /// Projects a point in simulated time onto the 24h dial. Negative epochs wrap correctly.
    static constexpr TimeOfDay from(SimTime t) noexcept {
        const std::int64_t m = t.minutesSinceEpoch() % kMinutesPerDay;
        return TimeOfDay{m < 0 ? m + kMinutesPerDay : m};
    }

    constexpr std::int64_t minutesSinceMidnight() const noexcept { return value_; }

    constexpr std::int64_t hour() const noexcept { return value_ / 60; }

    constexpr std::int64_t minute() const noexcept { return value_ % 60; }

    friend constexpr bool operator==(TimeOfDay a, TimeOfDay b) noexcept {
        return a.value_ == b.value_;
    }

    friend constexpr bool operator!=(TimeOfDay a, TimeOfDay b) noexcept { return !(a == b); }

    friend constexpr bool operator<(TimeOfDay a, TimeOfDay b) noexcept {
        return a.value_ < b.value_;
    }

    friend constexpr bool operator>(TimeOfDay a, TimeOfDay b) noexcept { return b < a; }

    friend constexpr bool operator<=(TimeOfDay a, TimeOfDay b) noexcept { return !(b < a); }

    friend constexpr bool operator>=(TimeOfDay a, TimeOfDay b) noexcept { return !(a < b); }

  private:
    explicit constexpr TimeOfDay(std::int64_t minutesSinceMidnight) noexcept
        : value_(minutesSinceMidnight) {}

    std::int64_t value_ = 0;
};

/// The only way `core` learns what time it is.
class IClock {
  public:
    virtual ~IClock() = default;
    virtual SimTime now() const = 0;
};

/// Test and simulation clock: moves only when something moves it.
class ManualClock final : public IClock {
  public:
    explicit ManualClock(SimTime start = SimTime{0}) noexcept : now_(start) {}

    SimTime now() const override { return now_; }

    void advance(Minutes span) noexcept { now_ = now_ + span; }

    void setTo(SimTime t) noexcept { now_ = t; }

  private:
    SimTime now_;
};

} // namespace pump
