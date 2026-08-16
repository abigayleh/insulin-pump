#include "core/delivery/iob_tracker.h"

#include <algorithm>
#include <cmath>

namespace pump {

Result<InsulinModel> InsulinModel::create(Minutes duration, Minutes peak) {
    if (duration <= Minutes::zero() || peak <= Minutes::zero()) {
        return Error{ErrorCode::OutOfRange, "Insulin duration and peak must be positive"};
    }
    // Beyond this the curve's time constant is undefined or negative.
    if (peak * 2 >= duration) {
        return Error{ErrorCode::OutOfRange, "Insulin peak must occur before half the duration"};
    }

    const double td = static_cast<double>(duration.count());
    const double tp = static_cast<double>(peak.count());

    const double tau = tp * (1.0 - tp / td) / (1.0 - 2.0 * tp / td);
    const double a = 2.0 * tau / td;
    const double s = 1.0 / (1.0 - a + (1.0 + a) * std::exp(-td / tau));

    return InsulinModel{duration, peak, tau, a, s};
}

InsulinModel InsulinModel::rapidActing() {
    auto model = create(Minutes{300}, Minutes{75});
    // These constants satisfy create()'s preconditions by construction.
    PUMP_ENSURE(model.isOk(), "rapidActing() insulin model parameters are invalid");
    return std::move(model).take();
}

double InsulinModel::remainingFraction(Minutes elapsed) const noexcept {
    if (elapsed <= Minutes::zero()) {
        return 1.0;
    }
    // SAFETY: an exact zero at the duration is what guarantees doses retire. Relying on the
    // formula to converge would leave a residue that never quite decays.
    if (elapsed >= duration_) {
        return 0.0;
    }

    const double t = static_cast<double>(elapsed.count());
    const double td = static_cast<double>(duration_.count());
    const double e = std::exp(-t / tau_);
    const double fraction =
        1.0 - s_ * (1.0 - a_) * ((t * t / (tau_ * td * (1.0 - a_)) - t / tau_ - 1.0) * e + 1.0);

    // Guard the tails against floating-point overshoot outside [0, 1].
    return std::min(1.0, std::max(0.0, fraction));
}

void IOBTracker::add(SimTime at, Units amount) {
    if (!amount.isFinite() || amount <= Units::zero()) {
        return;
    }
    doses_.push_back(BolusRecord{at, amount});
}

Units IOBTracker::iobAt(SimTime now) const {
    Units total = Units::zero();
    for (const BolusRecord& dose : doses_) {
        total += dose.amount * model_.remainingFraction(now - dose.at);
    }
    return total;
}

void IOBTracker::prune(SimTime now) {
    const Minutes duration = model_.duration();
    doses_.erase(std::remove_if(doses_.begin(), doses_.end(),
                                [duration, now](const BolusRecord& dose) {
                                    return (now - dose.at) >= duration;
                                }),
                 doses_.end());
}

} // namespace pump
