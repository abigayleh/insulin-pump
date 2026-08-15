#pragma once

#include "core/log/event_log.h"
#include "core/safety/delivery_ticket.h"
#include "core/state/pump_state_machine.h"
#include "core/time/clock.h"
#include "core/units/duration.h"
#include "core/units/quantity.h"
#include "core/util/result.h"

#include <cstdint>
#include <vector>

namespace pump {

/// Configured delivery bounds. Every field is a hard ceiling, never a target.
struct SafetyLimits {
    Units maxSingleBolus{10.0};
    UnitsPerHour maxBasalRate{3.0};
    Units maxUnitsPerHour{15.0};
    Units maxUnitsPerDay{60.0};
    Minutes minBolusInterval{5};

    /// Rejects limits that are not internally consistent — a per-hour ceiling below the single
    /// bolus ceiling, for instance, would make the first check unreachable.
    Status validate() const;
};

struct DeliveryRequest {
    DeliveryKind kind = DeliveryKind::Bolus;
    Units amount;
    SimTime at;
};

/// The single gate every unit of insulin passes through.
///
/// SAFETY: checks run in a fixed order and the *first* failure is reported, so the reason
/// surfaced to the user is the most specific one. Nothing here is advisory: a request that fails
/// any check yields no ticket at all, and without a ticket the motor cannot be commanded.
///
/// SAFETY: totals are charged at authorization, not at completion. Counting only completed
/// deliveries would let a burst of authorizations each pass the hourly check independently.
/// `reconcile()` corrects the charge downward if less was actually delivered.
class SafetyMonitor {
  public:
    SafetyMonitor(SafetyLimits limits, const PumpStateMachine& state, IEventSink& log) noexcept
        : limits_(limits), state_(state), log_(log) {}

    /// The only way to obtain a DeliveryTicket.
    ///
    /// `reservoirRemaining` is passed in rather than read: `core` owns no hardware.
    Result<DeliveryTicket> authorize(const DeliveryRequest& request, Units reservoirRemaining);

    /// A basal *rate* ceiling, checked when a rate is selected rather than per tick.
    Status authorizeBasalRate(UnitsPerHour rate) const;

    /// Correct the charged amount once the motor reports what it actually moved.
    void reconcile(std::uint64_t authorizationId, Units actuallyDelivered);

    Units deliveredSince(SimTime since) const noexcept;

    Units deliveredInLastHour(SimTime now) const noexcept;

    Units deliveredInLastDay(SimTime now) const noexcept;

    const SafetyLimits& limits() const noexcept { return limits_; }

  private:
    struct Charge {
        std::uint64_t id = 0;
        SimTime at;
        Units amount;
        DeliveryKind kind = DeliveryKind::Bolus;
    };

    Result<DeliveryTicket> reject(const DeliveryRequest& request, Error error);
    void pruneOlderThanOneDay(SimTime now);
    const Charge* lastBolus() const noexcept;

    SafetyLimits limits_;
    const PumpStateMachine& state_;
    IEventSink& log_;
    std::vector<Charge> charges_;
    std::uint64_t nextAuthorizationId_ = 1;
};

} // namespace pump
