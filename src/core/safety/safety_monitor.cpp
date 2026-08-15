#include "core/safety/safety_monitor.h"

#include <algorithm>

namespace pump {

const char* describe(DeliveryKind kind) noexcept {
    switch (kind) {
    case DeliveryKind::Bolus:
        return "Bolus";
    case DeliveryKind::ExtendedIncrement:
        return "Extended bolus increment";
    case DeliveryKind::Basal:
        return "Basal";
    }
    return "Unknown delivery";
}

Status SafetyLimits::validate() const {
    if (!maxSingleBolus.isFinite() || !maxBasalRate.isFinite() || !maxUnitsPerHour.isFinite() ||
        !maxUnitsPerDay.isFinite()) {
        return Error{ErrorCode::NotFinite, "Safety limits must be finite"};
    }
    if (maxSingleBolus <= Units::zero() || maxBasalRate <= UnitsPerHour::zero() ||
        maxUnitsPerHour <= Units::zero() || maxUnitsPerDay <= Units::zero()) {
        return Error{ErrorCode::OutOfRange, "Safety limits must be positive"};
    }
    if (minBolusInterval < Minutes::zero()) {
        return Error{ErrorCode::Negative, "Minimum bolus interval cannot be negative"};
    }
    // A ceiling that sits above a wider-window ceiling can never be the binding constraint.
    if (maxSingleBolus > maxUnitsPerHour) {
        return Error{ErrorCode::InvalidTherapySettings,
                     "Maximum single bolus exceeds the hourly ceiling"};
    }
    if (maxUnitsPerHour > maxUnitsPerDay) {
        return Error{ErrorCode::InvalidTherapySettings,
                     "Hourly ceiling exceeds the daily ceiling"};
    }
    return ok();
}

Result<DeliveryTicket> SafetyMonitor::reject(const DeliveryRequest& request, Error error) {
    // SAFETY: rejections are logged as deliberately as authorizations. A dose that did not
    // happen, and why, is part of the device history.
    log_.record(request.at, EventType::BolusRejected, request.amount.count(), error.message());
    return error;
}

Result<DeliveryTicket> SafetyMonitor::authorize(const DeliveryRequest& request,
                                                Units reservoirRemaining) {
    pruneOlderThanOneDay(request.at);

    // 1. The number itself must be one we can act on.
    if (!request.amount.isFinite()) {
        return reject(request, Error{ErrorCode::NotFinite, "Requested dose is not a finite number"});
    }
    if (request.amount < Units::zero()) {
        return reject(request, Error{ErrorCode::Negative, "Requested dose is negative"});
    }

    // 2. The pump must be in a state where insulin may move at all.
    if (!state_.deliveryPermitted()) {
        return reject(request, Error{ErrorCode::DeliveryNotPermitted,
                                     "Pump is not delivering in its current mode"});
    }

    // 3. Per-dose ceiling. Applies to discrete boluses only: an extended increment is a slice of
    //    an already-approved total, and a basal tick is bounded by the rate check instead.
    if (request.kind == DeliveryKind::Bolus && request.amount > limits_.maxSingleBolus) {
        return reject(request, Error{ErrorCode::ExceedsMaxBolus});
    }

    // 4. Minimum spacing between discrete boluses, to prevent stacking by repeated taps.
    if (request.kind == DeliveryKind::Bolus && request.amount > Units::zero()) {
        const Charge* previous = lastBolus();
        if (previous != nullptr && (request.at - previous->at) < limits_.minBolusInterval) {
            return reject(request, Error{ErrorCode::BolusTooSoon});
        }
    }

    // 5. There must physically be enough insulin in the reservoir.
    if (!reservoirRemaining.isFinite() || request.amount > reservoirRemaining) {
        return reject(request, Error{ErrorCode::InsufficientReservoir});
    }

    // 6/7. Rolling-window totals.
    if (deliveredInLastHour(request.at) + request.amount > limits_.maxUnitsPerHour) {
        return reject(request, Error{ErrorCode::ExceedsHourlyLimit});
    }
    if (deliveredInLastDay(request.at) + request.amount > limits_.maxUnitsPerDay) {
        return reject(request, Error{ErrorCode::ExceedsDailyLimit});
    }

    const std::uint64_t id = nextAuthorizationId_++;
    charges_.push_back(Charge{id, request.at, request.amount, request.kind});

    // SAFETY: the authorization is written to the log *before* the ticket is handed out, so an
    // interruption between authorization and delivery still leaves a record that insulin was
    // about to move.
    log_.record(request.at,
                request.kind == DeliveryKind::Basal ? EventType::BasalAuthorized
                                                    : EventType::BolusAuthorized,
                request.amount.count(), describe(request.kind));

    return DeliveryTicket{request.amount, request.kind, request.at, id};
}

Status SafetyMonitor::authorizeBasalRate(UnitsPerHour rate) const {
    if (!rate.isFinite()) {
        return Error{ErrorCode::NotFinite, "Basal rate is not a finite number"};
    }
    if (rate < UnitsPerHour::zero()) {
        return Error{ErrorCode::Negative, "Basal rate is negative"};
    }
    if (rate > limits_.maxBasalRate) {
        return Error{ErrorCode::ExceedsMaxBasalRate};
    }
    return ok();
}

void SafetyMonitor::reconcile(std::uint64_t authorizationId, Units actuallyDelivered) {
    const auto it = std::find_if(charges_.begin(), charges_.end(), [authorizationId](
                                                                      const Charge& c) {
        return c.id == authorizationId;
    });
    if (it == charges_.end()) {
        return;
    }
    // SAFETY: the charge may only be corrected downward. If the motor claims it delivered more
    // than was authorized, the conservative figure is the one already recorded, and the
    // discrepancy is the occlusion detector's business, not an excuse to raise the ceiling.
    if (actuallyDelivered.isFinite() && actuallyDelivered >= Units::zero() &&
        actuallyDelivered < it->amount) {
        it->amount = actuallyDelivered;
    }
}

Units SafetyMonitor::deliveredSince(SimTime since) const noexcept {
    Units total = Units::zero();
    for (const Charge& c : charges_) {
        if (c.at >= since) {
            total += c.amount;
        }
    }
    return total;
}

Units SafetyMonitor::deliveredInLastHour(SimTime now) const noexcept {
    return deliveredSince(now - Minutes{60});
}

Units SafetyMonitor::deliveredInLastDay(SimTime now) const noexcept {
    return deliveredSince(now - Minutes{kMinutesPerDay});
}

void SafetyMonitor::pruneOlderThanOneDay(SimTime now) {
    const SimTime cutoff = now - Minutes{kMinutesPerDay};
    charges_.erase(std::remove_if(charges_.begin(), charges_.end(),
                                  [cutoff](const Charge& c) { return c.at < cutoff; }),
                   charges_.end());
}

const SafetyMonitor::Charge* SafetyMonitor::lastBolus() const noexcept {
    const Charge* latest = nullptr;
    for (const Charge& c : charges_) {
        if (c.kind != DeliveryKind::Bolus) {
            continue;
        }
        if (latest == nullptr || c.at > latest->at) {
            latest = &c;
        }
    }
    return latest;
}

} // namespace pump
