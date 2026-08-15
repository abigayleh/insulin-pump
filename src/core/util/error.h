#pragma once

namespace pump {

/// Every way an operation in the delivery path can fail.
///
/// Codes are stable and exhaustive: `describe()` switches over this enum with no `default:`
/// case, so adding a code fails to compile until it has a message.
enum class ErrorCode {
    // Input validation — a value arrived that is not a number we can act on.
    NotFinite,
    Negative,
    OutOfRange,

    // Safety limits — the value is well-formed but exceeds a configured bound.
    ExceedsMaxBolus,
    ExceedsMaxBasalRate,
    ExceedsHourlyLimit,
    ExceedsDailyLimit,
    BolusTooSoon,
    InsufficientReservoir,

    // State — the pump is not in a condition where this is allowed.
    DeliveryNotPermitted,
    InvalidTransition,
    AlarmActive,
    AlreadyInProgress,

    // Configuration — therapy settings or profiles are not internally consistent.
    InvalidBasalProfile,
    InvalidTherapySettings,

    NotFound,
};

const char* describe(ErrorCode code) noexcept;

/// A failure. Carries a code plus an optional static detail string.
///
/// `detail` must point at a string literal or other object of static storage duration — Error
/// does not own it. This keeps the error channel allocation-free.
class Error {
  public:
    explicit constexpr Error(ErrorCode code, const char* detail = nullptr) noexcept
        : code_(code), detail_(detail) {}

    constexpr ErrorCode code() const noexcept { return code_; }

    constexpr const char* detail() const noexcept { return detail_; }

    const char* message() const noexcept { return detail_ != nullptr ? detail_ : describe(code_); }

    friend constexpr bool operator==(const Error& a, const Error& b) noexcept {
        return a.code_ == b.code_;
    }

    friend constexpr bool operator!=(const Error& a, const Error& b) noexcept { return !(a == b); }

  private:
    ErrorCode code_;
    const char* detail_;
};

} // namespace pump
