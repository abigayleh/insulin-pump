#include "hal/simulated_devices.h"

#include <algorithm>
#include <cmath>

namespace pump::hal {

namespace {

constexpr double kTwoPi = 6.283185307179586;

/// A small deterministic hash used for CGM jitter.
///
/// Written out rather than taken from <random>: the standard's distributions are not specified
/// to produce identical sequences across implementations, and a scenario test that replays
/// differently on another toolchain is worthless.
double jitterFor(std::uint32_t seed, std::int64_t minute) {
    std::uint32_t x = seed ^ static_cast<std::uint32_t>(minute * 2654435761u);
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    // Map to [-1, 1].
    return (static_cast<double>(x) / 2147483647.5) - 1.0;
}

} // namespace

void SimulatedBattery::drain(Minutes elapsed) {
    if (elapsed <= Minutes::zero()) {
        return;
    }
    charge_ = std::max(0.0, charge_ - drainPerHour_ * elapsed.hours());
}

void SimulatedBattery::setChargeFraction(double fraction) noexcept {
    if (!std::isfinite(fraction)) {
        return;
    }
    charge_ = std::min(1.0, std::max(0.0, fraction));
}

Units SimulatedReservoir::withdraw(Units amount) {
    if (!amount.isFinite() || amount <= Units::zero()) {
        return Units::zero();
    }
    // SAFETY: the reservoir cannot go negative, and it never reports moving more than it held.
    const Units taken = minOf(amount, remaining_);
    remaining_ -= taken;
    return taken;
}

void SimulatedReservoir::fill(Units amount) {
    if (!amount.isFinite() || amount <= Units::zero()) {
        return;
    }
    remaining_ = minOf(capacity_, remaining_ + amount);
}

void SimulatedMotor::setDeliveryEfficiency(double efficiency) noexcept {
    if (!std::isfinite(efficiency)) {
        return;
    }
    efficiency_ = std::min(1.0, std::max(0.0, efficiency));
}

Units SimulatedMotor::deliver(const DeliveryTicket& ticket) {
    const Units intended = ticket.amount() * efficiency_;
    const Units moved = reservoir_.withdraw(intended);
    totalDelivered_ += moved;

    // Written after the fact: the authorization record was already logged by the safety monitor
    // before this call, so an interruption here still leaves the intent on record.
    log_.record(ticket.authorizedAt(),
                ticket.kind() == DeliveryKind::Basal ? EventType::BasalDelivered
                                                     : EventType::BolusDelivered,
                moved.count(), describe(ticket.kind()));
    return moved;
}

CgmSample ScriptedCgmSource::sampleAt(SimTime when) const {
    CgmSample sample;
    sample.at = when;
    sample.valid = signalPresent_;

    if (!signalPresent_) {
        sample.value = MgPerDl::zero();
        return sample;
    }

    // A fixed diurnal shape: lowest around 03:00, highest around 15:00.
    const std::int64_t minute = TimeOfDay::from(when).minutesSinceMidnight();
    const double phase = kTwoPi * (static_cast<double>(minute) - 180.0) / 1440.0;
    const double value = 125.0 + 35.0 * std::sin(phase) + 4.0 * jitterFor(seed_, minute);

    sample.value = MgPerDl{std::max(40.0, std::min(400.0, value))};
    return sample;
}

} // namespace pump::hal
