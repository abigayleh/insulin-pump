#pragma once

#include "core/util/error.h"
#include "core/util/panic.h"

#include <utility>
#include <variant>

namespace pump {

/// Placeholder payload for operations that succeed without producing a value.
struct Unit {};

/// The error channel for everything in the delivery path.
///
/// Exceptions are not used in `core` (they are permitted only in `main()` and in tests), so any
/// operation that can fail returns a Result. It is `[[nodiscard]]`: ignoring a failure is a
/// compile-time diagnostic rather than a silently swallowed error.
template <typename T, typename E = Error>
class [[nodiscard]] Result {
  public:
    // Implicit on purpose: `return Units{3.0};` and `return Error{ErrorCode::Negative};` both
    // read cleanly at the call site, and T is never constructible from E in this codebase.
    // cppcheck-suppress noExplicitConstructor
    Result(T value) : slot_(std::in_place_index<0>, std::move(value)) {}

    // cppcheck-suppress noExplicitConstructor
    Result(E error) : slot_(std::in_place_index<1>, std::move(error)) {}

    bool isOk() const noexcept { return slot_.index() == 0; }

    explicit operator bool() const noexcept { return isOk(); }

    /// Precondition: isOk(). Violating it halts — see panic().
    const T& value() const& {
        PUMP_ENSURE(isOk(), "Result::value() called on an error Result");
        return std::get<0>(slot_);
    }

    T take() && {
        PUMP_ENSURE(isOk(), "Result::take() called on an error Result");
        return std::get<0>(std::move(slot_));
    }

    /// Precondition: !isOk().
    const E& error() const& {
        PUMP_ENSURE(!isOk(), "Result::error() called on a successful Result");
        return std::get<1>(slot_);
    }

    T valueOr(T fallback) const { return isOk() ? std::get<0>(slot_) : std::move(fallback); }

  private:
    std::variant<T, E> slot_;
};

/// An operation that either succeeds or reports why it did not.
using Status = Result<Unit>;

inline Status ok() noexcept {
    return Status(Unit{});
}

} // namespace pump
