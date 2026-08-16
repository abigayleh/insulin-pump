#pragma once

#include "core/log/event_log.h"
#include "hal/interfaces.h"

#include <cstdint>

namespace pump::hal {

class SimulatedBattery final : public IBattery {
  public:
    explicit SimulatedBattery(double percentPerHour = 1.5) noexcept
        : drainPerHour_(percentPerHour / 100.0) {}

    double chargeFraction() const override { return charge_; }

    void drain(Minutes elapsed) override;

    void setChargeFraction(double fraction) noexcept;

  private:
    double charge_ = 1.0;
    double drainPerHour_;
};

class SimulatedReservoir final : public IReservoir {
  public:
    explicit SimulatedReservoir(Units capacity = Units{300.0}) noexcept
        : capacity_(capacity), remaining_(capacity) {}

    Units remaining() const override { return remaining_; }

    Units capacity() const override { return capacity_; }

    /// Never goes below empty and never reports more than it held.
    Units withdraw(Units amount) override;

    void fill(Units amount) override;

  private:
    Units capacity_;
    Units remaining_;
};

/// The simulated pump motor.
///
/// `deliveryEfficiency` models a partially blocked line: at 1.0 the motor moves exactly what was
/// authorized, below that it moves proportionally less. The shortfall is what the occlusion
/// detector watches for.
class SimulatedMotor final : public IMotor {
  public:
    SimulatedMotor(IReservoir& reservoir, IEventSink& log) noexcept
        : reservoir_(reservoir), log_(log) {}

    Units deliver(const DeliveryTicket& ticket) override;

    void setDeliveryEfficiency(double efficiency) noexcept;

    double deliveryEfficiency() const noexcept { return efficiency_; }

    Units totalDelivered() const noexcept { return totalDelivered_; }

  private:
    IReservoir& reservoir_;
    IEventSink& log_;
    double efficiency_ = 1.0;
    Units totalDelivered_;
};

/// A deterministic stand-in for the patient physiology model.
///
/// This is a placeholder, not a model of anything: it replays a fixed diurnal curve with seeded
/// jitter so the UI has a number to show and scenario tests stay reproducible. It implements the
/// same `ICgmSource` the real model will, so replacing it is a one-line change in the
/// composition root. Nothing downstream should assume the values mean anything physiological.
class ScriptedCgmSource final : public ICgmSource {
  public:
    explicit ScriptedCgmSource(std::uint32_t seed = 1u) noexcept : seed_(seed) {}

    CgmSample sampleAt(SimTime when) const override;

    /// Simulates loss of signal; samples report `valid == false` while set.
    void setSignalPresent(bool present) noexcept { signalPresent_ = present; }

    bool signalPresent() const noexcept { return signalPresent_; }

  private:
    std::uint32_t seed_;
    bool signalPresent_ = true;
};

} // namespace pump::hal
