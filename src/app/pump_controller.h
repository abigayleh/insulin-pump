#pragma once

#include "core/delivery/basal_scheduler.h"
#include "core/delivery/bolus_calculator.h"
#include "core/delivery/extended_bolus.h"
#include "core/delivery/iob_tracker.h"
#include "core/log/event_log.h"
#include "core/safety/alarm_manager.h"
#include "core/safety/occlusion_detector.h"
#include "core/safety/safety_monitor.h"
#include "core/state/pump_state_machine.h"
#include "core/time/clock.h"
#include "hal/simulated_devices.h"

namespace pump::app {

struct PumpConfiguration {
    SafetyLimits limits;
    TherapySettings therapy;
    InsulinModel insulin = InsulinModel::rapidActing();
    Units reservoirCapacity{300.0};
    Units lowReservoirThreshold{20.0};

    /// Residual volume at or below which the reservoir counts as empty.
    ///
    /// Not zero, and it cannot be: the safety monitor refuses any dose larger than what remains,
    /// so the last fraction of a unit can never be drawn and `remaining()` would never actually
    /// reach zero. Alarming on a small residual is also what a real pump does — the cartridge is
    /// declared empty while a little insulin is still physically in it.
    Units emptyReservoirThreshold{0.5};
    double lowBatteryFraction = 0.15;
    SimTime startTime{6 * 60}; ///< 06:00 on day 0.
    std::uint32_t cgmSeed = 1u;

    /// Band shaded on the glucose trace, and the thresholds behind the in/above/below readout.
    ///
    /// These are display annotations for a simulated trace — where to shade the chart and what
    /// word to put under the number. They are not therapy targets and nothing computes a dose
    /// from them; the correction setpoint is `TherapySettings::targetBg`.
    MgPerDl displayBandLow{70.0};
    MgPerDl displayBandHigh{180.0};
};

/// Everything the UI needs to render a frame, gathered in one immutable snapshot.
struct PumpStatus {
    Mode mode = Mode::Startup;
    SimTime now;
    MgPerDl glucose;
    bool glucoseValid = false;
    Units iob;
    UnitsPerHour activeBasalRate;
    Units reservoirRemaining;
    Units reservoirCapacity;
    double batteryFraction = 1.0;
    bool extendedBolusActive = false;
    Units extendedBolusRemaining;
    bool alarmPending = false;
    bool deliveryPermitted = false;
};

/// Composition root and the single surface the UI talks to.
///
/// SAFETY: the UI holds no therapy logic and no direct reference to the motor, the reservoir, or
/// the safety monitor. It asks this facade for a status snapshot and sends it intents; every dose
/// still goes through `SafetyMonitor` on the way to the motor. A widget cannot deliver insulin.
///
/// Non-copyable and non-movable: the collaborators below hold references to one another, so the
/// object must stay where it was built.
class PumpController {
  public:
    PumpController(PumpConfiguration config, BasalProfile profile);

    PumpController(const PumpController&) = delete;
    PumpController& operator=(const PumpController&) = delete;
    PumpController(PumpController&&) = delete;
    PumpController& operator=(PumpController&&) = delete;

    /// Runs the power-on self test and brings the pump up.
    void start();

    /// Advances simulated time and settles everything that follows from it: battery drain, basal
    /// accrual, extended bolus increments, a fresh CGM sample, and the condition checks.
    void tick(Minutes step);

    PumpStatus status() const;

    /// Computes a recommendation without delivering anything.
    Result<BolusBreakdown> previewBolus(Grams carbs, MgPerDl currentBg) const;

    /// Requests a discrete bolus. Returns the amount actually delivered.
    Result<Units> deliverBolus(Units amount);

    Result<Units> startExtendedBolus(const ExtendedBolusPlan& plan);

    Status suspend();
    Status resume();
    Status selectMode(Mode mode);
    Status acknowledgeAlarm(AlarmCode code);

    Status setBasalProfile(BasalProfile profile);

    // --- Simulation controls, for the UI's fault-injection panel ---
    void setDeliveryEfficiency(double efficiency) { motor_.setDeliveryEfficiency(efficiency); }

    void setCgmSignalPresent(bool present) { cgm_.setSignalPresent(present); }

    void setBatteryFraction(double fraction) { battery_.setChargeFraction(fraction); }

    void refillReservoir();

    const EventLog& log() const noexcept { return log_; }

    const AlarmManager& alarms() const noexcept { return alarms_; }

    const BasalProfile& basalProfile() const noexcept { return basal_.profile(); }

    const TherapySettings& therapy() const noexcept { return config_.therapy; }

    const SafetyLimits& limits() const noexcept { return config_.limits; }

    const OcclusionDetector& occlusion() const noexcept { return occlusion_; }

    // --- Read-only views, for the instrumentation panels ---
    //
    // These widen what the UI can *see*, never what it can do. Each is const and hands back an
    // object the controller already owns; none of them opens a path to the motor.

    const IOBTracker& iobTracker() const noexcept { return iob_; }

    const SafetyMonitor& safety() const noexcept { return monitor_; }

    /// Glucose at an arbitrary point, used to draw the trailing window. The scripted source is a
    /// pure function of time, so sampling the past is exact rather than a replay of stored points.
    hal::CgmSample glucoseAt(SimTime when) const { return cgm_.sampleAt(when); }

    std::uint32_t cgmSeed() const noexcept { return config_.cgmSeed; }

    MgPerDl displayBandLow() const noexcept { return config_.displayBandLow; }

    MgPerDl displayBandHigh() const noexcept { return config_.displayBandHigh; }

    SimTime now() const noexcept { return clock_.now(); }

  private:
    /// Pushes a dose through the safety monitor and, if authorized, the motor. Returns what
    /// actually moved.
    Result<Units> deliverThroughSafetyMonitor(DeliveryKind kind, Units amount);

    void accrueBasal();
    void runExtendedBolus();
    void evaluateConditions();
    void raiseAndSuspend(AlarmCode code);

    PumpConfiguration config_;
    EventLog log_;
    ManualClock clock_;
    PumpStateMachine state_;
    AlarmManager alarms_;
    SafetyMonitor monitor_;
    hal::SimulatedReservoir reservoir_;
    hal::SimulatedBattery battery_;
    hal::SimulatedMotor motor_;
    hal::ScriptedCgmSource cgm_;
    OcclusionDetector occlusion_;
    BasalScheduler basal_;
    IOBTracker iob_;
    ExtendedBolus extended_;

    /// Watermark for basal accrual — insulin is owed for the span since this point.
    SimTime basalAccruedTo_;
    bool started_ = false;
};

} // namespace pump::app
