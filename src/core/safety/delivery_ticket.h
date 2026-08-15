#pragma once

#include "core/time/clock.h"
#include "core/units/quantity.h"

#include <cstdint>

namespace pump {

class SafetyMonitor;

enum class DeliveryKind {
    Bolus,             ///< A discrete user-requested dose.
    ExtendedIncrement, ///< One slice of an extended bolus.
    Basal,             ///< One tick's worth of background insulin.
};

const char* describe(DeliveryKind kind) noexcept;

/// Authorization to move the motor exactly once.
///
/// SAFETY: this is the structural enforcement of "every delivery command passes through
/// SafetyMonitor". `IMotor::deliver()` requires a ticket, and the only constructor is private to
/// SafetyMonitor — no other code in the program can manufacture one. A path to the motor that
/// skips the limit checks is therefore a compile error rather than something review has to catch.
///
/// SAFETY: the ticket is move-only, so an authorization cannot be copied and redeemed twice.
class DeliveryTicket {
  public:
    DeliveryTicket(const DeliveryTicket&) = delete;
    DeliveryTicket& operator=(const DeliveryTicket&) = delete;
    DeliveryTicket(DeliveryTicket&&) noexcept = default;
    DeliveryTicket& operator=(DeliveryTicket&&) noexcept = default;
    ~DeliveryTicket() = default;

    Units amount() const noexcept { return amount_; }

    DeliveryKind kind() const noexcept { return kind_; }

    SimTime authorizedAt() const noexcept { return authorizedAt_; }

    /// Correlates the authorization record in the event log with the delivery that followed.
    std::uint64_t authorizationId() const noexcept { return authorizationId_; }

  private:
    DeliveryTicket(Units amount, DeliveryKind kind, SimTime at, std::uint64_t id) noexcept
        : amount_(amount), kind_(kind), authorizedAt_(at), authorizationId_(id) {}

    friend class SafetyMonitor;

    Units amount_;
    DeliveryKind kind_;
    SimTime authorizedAt_;
    std::uint64_t authorizationId_;
};

} // namespace pump
