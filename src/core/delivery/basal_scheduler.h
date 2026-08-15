#pragma once

#include "core/delivery/basal_profile.h"
#include "core/time/clock.h"
#include "core/units/quantity.h"

namespace pump {

/// Turns a 24-hour profile into insulin owed over an arbitrary span of simulated time.
///
/// SAFETY: `insulinBetween()` walks segment boundaries rather than sampling the rate once per
/// tick. A span that crosses a rate change — or crosses midnight, or covers several days after a
/// long pause — is accounted for exactly, so no insulin is silently attributed to the wrong rate.
class BasalScheduler {
  public:
    explicit BasalScheduler(BasalProfile profile) noexcept : profile_(std::move(profile)) {}

    UnitsPerHour rateAt(SimTime when) const { return profile_.rateAt(TimeOfDay::from(when)); }

    /// Insulin owed over [from, to). Returns zero if `to` is not after `from`, so a clock that
    /// fails to advance — or steps backwards — cannot produce a dose.
    Units insulinBetween(SimTime from, SimTime to) const;

    void setProfile(BasalProfile profile) noexcept { profile_ = std::move(profile); }

    const BasalProfile& profile() const noexcept { return profile_; }

  private:
    BasalProfile profile_;
};

} // namespace pump
