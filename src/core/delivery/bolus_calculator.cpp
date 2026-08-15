#include "core/delivery/bolus_calculator.h"

namespace pump {

Status TherapySettings::validate() const {
    if (!icr.isFinite() || !correctionFactor.isFinite() || !targetBg.isFinite()) {
        return Error{ErrorCode::NotFinite, "Therapy settings must be finite"};
    }
    // Both appear as divisors; zero or negative would produce an infinite or inverted dose.
    if (icr <= GramsPerUnit::zero()) {
        return Error{ErrorCode::InvalidTherapySettings, "Insulin-to-carb ratio must be positive"};
    }
    if (correctionFactor <= MgPerDlPerUnit::zero()) {
        return Error{ErrorCode::InvalidTherapySettings, "Correction factor must be positive"};
    }
    if (targetBg <= MgPerDl::zero()) {
        return Error{ErrorCode::InvalidTherapySettings, "Target glucose must be positive"};
    }
    return ok();
}

Result<BolusBreakdown> calculateBolus(const TherapySettings& settings, Grams carbs,
                                      MgPerDl currentBg, Units iob) {
    const Status settingsOk = settings.validate();
    if (!settingsOk.isOk()) {
        return settingsOk.error();
    }

    // SAFETY: every input is screened before it reaches the arithmetic. A NaN carb entry or an
    // infinite glucose reading must fail here, not silently produce a NaN dose that later
    // comparisons against the safety limits would evaluate as false.
    if (!carbs.isFinite() || !currentBg.isFinite() || !iob.isFinite()) {
        return Error{ErrorCode::NotFinite, "Bolus inputs must be finite"};
    }
    if (carbs < Grams::zero()) {
        return Error{ErrorCode::Negative, "Carbohydrate amount is negative"};
    }
    if (currentBg <= MgPerDl::zero()) {
        return Error{ErrorCode::OutOfRange, "Glucose reading must be positive"};
    }
    if (iob < Units::zero()) {
        return Error{ErrorCode::Negative, "Insulin on board is negative"};
    }

    BolusBreakdown breakdown;
    breakdown.carbPortion = carbs / settings.icr;
    breakdown.correctionPortion = (currentBg - settings.targetBg) / settings.correctionFactor;
    breakdown.iobSubtracted = iob;

    const Units total = breakdown.carbPortion + breakdown.correctionPortion - iob;
    breakdown.clampedAtZero = total < Units::zero();
    breakdown.recommended = breakdown.clampedAtZero ? Units::zero() : total;

    // The inputs were all finite, so this cannot fire; it is here because a dose is the one value
    // in this program that must never be wrong, and the check costs nothing.
    if (!breakdown.recommended.isFinite()) {
        return Error{ErrorCode::NotFinite, "Computed dose is not a finite number"};
    }

    return breakdown;
}

} // namespace pump
