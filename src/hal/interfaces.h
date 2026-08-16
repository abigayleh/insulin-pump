#pragma once

#include "core/safety/delivery_ticket.h"
#include "core/time/clock.h"
#include "core/units/duration.h"
#include "core/units/quantity.h"
#include "core/util/result.h"

namespace pump::hal {

/// Interface-first: `core` and `app` depend on these, never on the simulated implementations, so
/// swapping the simulation for anything else is a wiring change and nothing more.
class IBattery {
  public:
    virtual ~IBattery() = default;

    /// Remaining charge in [0, 1].
    virtual double chargeFraction() const = 0;

    virtual void drain(Minutes elapsed) = 0;
};

class IReservoir {
  public:
    virtual ~IReservoir() = default;

    virtual Units remaining() const = 0;
    virtual Units capacity() const = 0;

    /// Removes up to `amount` and reports how much was actually available.
    virtual Units withdraw(Units amount) = 0;

    virtual void fill(Units amount) = 0;
};

/// The actuator. The only way in is with a ticket.
///
/// SAFETY: `deliver()` takes a `DeliveryTicket`, and only `SafetyMonitor` can construct one. This
/// signature is what makes it impossible to reach the motor without passing the limit checks.
class IMotor {
  public:
    virtual ~IMotor() = default;

    /// Returns how much insulin actually moved, which may be less than the ticket authorized.
    virtual Units deliver(const DeliveryTicket& ticket) = 0;
};

struct CgmSample {
    SimTime at;
    MgPerDl value;
    bool valid = false;
};

class ICgmSource {
  public:
    virtual ~ICgmSource() = default;

    virtual CgmSample sampleAt(SimTime when) const = 0;
};

} // namespace pump::hal
