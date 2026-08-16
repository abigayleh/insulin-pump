#pragma once

#include "core/time/clock.h"
#include "core/units/quantity.h"

namespace pump {

/// Watches for insulin that was commanded but did not arrive.
///
/// A blocked or kinked line shows up as the motor consistently moving less than it was told to.
/// The detector accumulates that shortfall and reports when it passes a threshold; a delivery
/// that completes in full clears the accumulator, so ordinary rounding never accumulates into a
/// false alarm.
///
/// This reports divergence only. An empty reservoir produces the same signature, so the caller
/// decides which condition to raise — the detector does not guess.
class OcclusionDetector {
  public:
    explicit OcclusionDetector(Units threshold = Units{0.5}) noexcept : threshold_(threshold) {}

    void observe(Units commanded, Units delivered, SimTime at);

    bool isOccluded() const noexcept { return shortfall_ >= threshold_; }

    Units cumulativeShortfall() const noexcept { return shortfall_; }

    SimTime lastObservedAt() const noexcept { return lastObservedAt_; }

    Units threshold() const noexcept { return threshold_; }

    void reset() noexcept { shortfall_ = Units::zero(); }

  private:
    Units threshold_;
    Units shortfall_;
    SimTime lastObservedAt_;
};

} // namespace pump
