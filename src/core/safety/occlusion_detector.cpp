#include "core/safety/occlusion_detector.h"

namespace pump {

void OcclusionDetector::observe(Units commanded, Units delivered, SimTime at) {
    lastObservedAt_ = at;

    // SAFETY: unusable numbers are treated as a total shortfall rather than ignored. A motor that
    // cannot say what it delivered is not evidence that delivery succeeded.
    if (!commanded.isFinite() || !delivered.isFinite()) {
        shortfall_ += maxOf(commanded.isFinite() ? commanded : threshold_, Units::zero());
        return;
    }

    if (commanded <= Units::zero()) {
        return;
    }

    const Units missing = commanded - delivered;
    if (missing <= Units::zero()) {
        // Delivered in full: the line is moving, so earlier suspicion is cleared.
        shortfall_ = Units::zero();
        return;
    }

    shortfall_ += missing;
}

} // namespace pump
