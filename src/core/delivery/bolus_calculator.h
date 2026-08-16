#pragma once

#include "core/units/quantity.h"
#include "core/util/result.h"

namespace pump {

/// The per-user parameters the bolus calculation depends on.
struct TherapySettings {
    GramsPerUnit icr{10.0};                ///< Insulin-to-carb ratio, g/U.
    MgPerDlPerUnit correctionFactor{50.0}; ///< Correction factor (CF / ISF), (mg/dL)/U.
    MgPerDl targetBg{110.0};               ///< Setpoint the correction drives toward.

    Status validate() const;
};

/// Every term of the calculation, not just the answer.
///
/// The UI renders these fields rather than recomputing anything, which keeps therapy logic out of
/// the presentation layer and means what the user sees is by construction what was calculated.
struct BolusBreakdown {
    Units carbPortion;          ///< carbs ÷ ICR
    Units correctionPortion;    ///< (current BG − target BG) ÷ CF; negative below target
    Units iobSubtracted;        ///< IOB deducted from the total
    Units recommended;          ///< The final, clamped result
    bool clampedAtZero = false; ///< True when the terms summed below zero
};

/// Computes a recommended bolus.
///
/// SAFETY: IOB is subtracted before the result is returned, never afterwards and never
/// optionally. Omitting it is what causes doses to stack.
///
/// SAFETY: the result is clamped at zero. A negative recommendation has no physical meaning —
/// insulin cannot be withdrawn — and must never propagate as a value.
///
/// Note on scope: this applies IOB against the combined total, as specified for this simulator.
/// Some commercial pumps instead deduct IOB from the correction term only; the two agree except
/// when IOB exceeds the correction.
Result<BolusBreakdown> calculateBolus(const TherapySettings& settings, Grams carbs,
                                      MgPerDl currentBg, Units iob);

} // namespace pump
