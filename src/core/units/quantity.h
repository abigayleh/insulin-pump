#pragma once

#include "core/util/result.h"

#include <cmath>

namespace pump {

/// A dimensioned scalar. `Tag` gives each physical quantity its own incompatible type.
///
/// SAFETY: construction from `double` is explicit, so a naked numeric can never silently become
/// a clinical quantity — `deliverBolus(3.5)` does not compile, `deliverBolus(Units{3.5})` does.
/// Mixing dimensions (`Units{1} + Grams{1}`) does not compile either. Unit confusion is the
/// classic insulin pump defect class; this is the structural defence against it.
template <typename Tag>
class Quantity {
  public:
    constexpr Quantity() noexcept = default;

    explicit constexpr Quantity(double value) noexcept : value_(value) {}

    static constexpr Quantity zero() noexcept { return Quantity{0.0}; }

    /// Escape hatch to a raw double. Named `count()` rather than `value()` so that stripping the
    /// dimension is visible at the call site and easy to grep for in review.
    constexpr double count() const noexcept { return value_; }

    bool isFinite() const noexcept { return std::isfinite(value_); }

    constexpr Quantity operator-() const noexcept { return Quantity{-value_}; }

    constexpr Quantity operator+(Quantity rhs) const noexcept {
        return Quantity{value_ + rhs.value_};
    }

    constexpr Quantity operator-(Quantity rhs) const noexcept {
        return Quantity{value_ - rhs.value_};
    }

    constexpr Quantity operator*(double scalar) const noexcept {
        return Quantity{value_ * scalar};
    }

    constexpr Quantity operator/(double scalar) const noexcept {
        return Quantity{value_ / scalar};
    }

    /// Same-dimension division yields a dimensionless ratio.
    constexpr double operator/(Quantity rhs) const noexcept { return value_ / rhs.value_; }

    Quantity& operator+=(Quantity rhs) noexcept {
        value_ += rhs.value_;
        return *this;
    }

    Quantity& operator-=(Quantity rhs) noexcept {
        value_ -= rhs.value_;
        return *this;
    }

    friend constexpr bool operator==(Quantity a, Quantity b) noexcept {
        return a.value_ == b.value_;
    }

    friend constexpr bool operator!=(Quantity a, Quantity b) noexcept { return !(a == b); }

    friend constexpr bool operator<(Quantity a, Quantity b) noexcept { return a.value_ < b.value_; }

    friend constexpr bool operator>(Quantity a, Quantity b) noexcept { return b < a; }

    friend constexpr bool operator<=(Quantity a, Quantity b) noexcept { return !(b < a); }

    friend constexpr bool operator>=(Quantity a, Quantity b) noexcept { return !(a < b); }

  private:
    double value_ = 0.0;
};

template <typename Tag>
constexpr Quantity<Tag> operator*(double scalar, Quantity<Tag> q) noexcept {
    return q * scalar;
}

template <typename Tag>
constexpr Quantity<Tag> minOf(Quantity<Tag> a, Quantity<Tag> b) noexcept {
    return a < b ? a : b;
}

template <typename Tag>
constexpr Quantity<Tag> maxOf(Quantity<Tag> a, Quantity<Tag> b) noexcept {
    return a < b ? b : a;
}

template <typename Tag>
constexpr Quantity<Tag> clampTo(Quantity<Tag> v, Quantity<Tag> lo, Quantity<Tag> hi) noexcept {
    return minOf(maxOf(v, lo), hi);
}

// --- The dimensions ------------------------------------------------------------------------

struct UnitsTag {};          // insulin, U
struct MgPerDlTag {};        // blood glucose concentration, mg/dL
struct GramsTag {};          // carbohydrate, g
struct UnitsPerHourTag {};   // basal rate, U/h
struct GramsPerUnitTag {};   // insulin-to-carb ratio (ICR), g/U
struct MgPerDlPerUnitTag {}; // correction factor (CF / ISF), (mg/dL)/U

using Units = Quantity<UnitsTag>;
using MgPerDl = Quantity<MgPerDlTag>;
using Grams = Quantity<GramsTag>;
using UnitsPerHour = Quantity<UnitsPerHourTag>;
using GramsPerUnit = Quantity<GramsPerUnitTag>;
using MgPerDlPerUnit = Quantity<MgPerDlPerUnitTag>;

// --- Dimensional conversions ---------------------------------------------------------------
//
// These are the only ways to cross between dimensions. Because they are the only ways, the two
// halves of the bolus formula are checked by the compiler: carbs must be divided by an ICR and
// a glucose delta must be divided by a CF, and each yields Units. No other pairing type-checks.

/// Carb portion of a bolus: carbohydrate ÷ insulin-to-carb ratio.
constexpr Units operator/(Grams carbs, GramsPerUnit icr) noexcept {
    return Units{carbs.count() / icr.count()};
}

/// Correction portion of a bolus: glucose delta ÷ correction factor.
constexpr Units operator/(MgPerDl delta, MgPerDlPerUnit cf) noexcept {
    return Units{delta.count() / cf.count()};
}

/// Expected glucose movement from a dose.
constexpr MgPerDl operator*(Units dose, MgPerDlPerUnit cf) noexcept {
    return MgPerDl{dose.count() * cf.count()};
}

/// Carbohydrate covered by a dose.
constexpr Grams operator*(Units dose, GramsPerUnit icr) noexcept {
    return Grams{dose.count() * icr.count()};
}

// --- Validated construction ----------------------------------------------------------------

/// Build a quantity from an untrusted double, rejecting anything not deliverable.
///
/// SAFETY: NaN, infinity, and negative values are hard errors here rather than values that flow
/// onward. This is the boundary where numbers from the UI, a config file, or a sensor become
/// clinical quantities.
template <typename Tag>
Result<Quantity<Tag>> checked(double value) noexcept {
    if (!std::isfinite(value)) {
        return Error{ErrorCode::NotFinite};
    }
    if (value < 0.0) {
        return Error{ErrorCode::Negative};
    }
    return Quantity<Tag>{value};
}

/// As `checked()`, but permits negative values. For genuinely signed quantities such as the
/// glucose delta `(current_bg - target_bg)`, which is negative below target.
template <typename Tag>
Result<Quantity<Tag>> checkedSigned(double value) noexcept {
    if (!std::isfinite(value)) {
        return Error{ErrorCode::NotFinite};
    }
    return Quantity<Tag>{value};
}

} // namespace pump
