#pragma once

#include "core/units/quantity.h"

#include <cstdint>

namespace pump {

/// A duration in whole minutes.
///
/// SAFETY: integer-backed, not floating point. Basal segment boundaries, IOB decay windows, and
/// minimum-interval checks are all compared for equality against these values; accumulated
/// floating-point drift in a scheduler is a determinism bug waiting to happen.
class Minutes {
  public:
    constexpr Minutes() noexcept = default;

    explicit constexpr Minutes(std::int64_t value) noexcept : value_(value) {}

    static constexpr Minutes fromHours(std::int64_t hours) noexcept { return Minutes{hours * 60}; }

    static constexpr Minutes zero() noexcept { return Minutes{0}; }

    constexpr std::int64_t count() const noexcept { return value_; }

    constexpr double hours() const noexcept { return static_cast<double>(value_) / 60.0; }

    constexpr Minutes operator+(Minutes rhs) const noexcept { return Minutes{value_ + rhs.value_}; }

    constexpr Minutes operator-(Minutes rhs) const noexcept { return Minutes{value_ - rhs.value_}; }

    constexpr Minutes operator-() const noexcept { return Minutes{-value_}; }

    constexpr Minutes operator*(std::int64_t scalar) const noexcept {
        return Minutes{value_ * scalar};
    }

    Minutes& operator+=(Minutes rhs) noexcept {
        value_ += rhs.value_;
        return *this;
    }

    friend constexpr bool operator==(Minutes a, Minutes b) noexcept { return a.value_ == b.value_; }

    friend constexpr bool operator!=(Minutes a, Minutes b) noexcept { return !(a == b); }

    friend constexpr bool operator<(Minutes a, Minutes b) noexcept { return a.value_ < b.value_; }

    friend constexpr bool operator>(Minutes a, Minutes b) noexcept { return b < a; }

    friend constexpr bool operator<=(Minutes a, Minutes b) noexcept { return !(b < a); }

    friend constexpr bool operator>=(Minutes a, Minutes b) noexcept { return !(a < b); }

  private:
    std::int64_t value_ = 0;
};

constexpr Minutes minOf(Minutes a, Minutes b) noexcept {
    return a < b ? a : b;
}

constexpr Minutes maxOf(Minutes a, Minutes b) noexcept {
    return a < b ? b : a;
}

/// Insulin accumulated by running a basal rate for a span of time.
constexpr Units operator*(UnitsPerHour rate, Minutes span) noexcept {
    return Units{rate.count() * (static_cast<double>(span.count()) / 60.0)};
}

constexpr Units operator*(Minutes span, UnitsPerHour rate) noexcept {
    return rate * span;
}

} // namespace pump
