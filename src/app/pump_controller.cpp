#include "app/pump_controller.h"

namespace pump::app {

PumpController::PumpController(PumpConfiguration config, BasalProfile profile)
    : config_(config), clock_(config.startTime), state_(log_), alarms_(log_),
      monitor_(config.limits, state_, log_), reservoir_(config.reservoirCapacity), battery_(),
      motor_(reservoir_, log_), cgm_(config.cgmSeed), occlusion_(), basal_(std::move(profile)),
      iob_(config.insulin), extended_(log_), basalAccruedTo_(config.startTime) {}

void PumpController::start() {
    if (started_) {
        return;
    }
    started_ = true;
    log_.record(clock_.now(), EventType::PumpStarted, 0.0, "Simulation started");

    // SAFETY: a pump whose limits are not internally consistent does not come up delivering.
    const Status limitsOk = config_.limits.validate();
    const Status therapyOk = config_.therapy.validate();
    const ModeEvent outcome = (limitsOk.isOk() && therapyOk.isOk()) ? ModeEvent::SelfTestPassed
                                                                    : ModeEvent::SelfTestFailed;
    static_cast<void>(state_.handle(outcome, clock_.now()));

    if (outcome == ModeEvent::SelfTestFailed) {
        raiseAndSuspend(AlarmCode::DeliveryFault);
    }
    evaluateConditions();
}

void PumpController::tick(Minutes step) {
    if (!started_ || step <= Minutes::zero()) {
        return;
    }

    clock_.advance(step);
    battery_.drain(step);

    accrueBasal();
    runExtendedBolus();

    const SimTime currentTime = clock_.now();
    const hal::CgmSample sample = cgm_.sampleAt(currentTime);
    if (sample.valid) {
        log_.record(currentTime, EventType::CgmReading, sample.value.count(), "CGM");
    }

    iob_.prune(currentTime);
    evaluateConditions();
}

Result<Units> PumpController::deliverThroughSafetyMonitor(DeliveryKind kind, Units amount) {
    DeliveryRequest request;
    request.kind = kind;
    request.amount = amount;
    request.at = clock_.now();

    auto authorization = monitor_.authorize(request, reservoir_.remaining());
    if (!authorization.isOk()) {
        return authorization.error();
    }

    const DeliveryTicket ticket = std::move(authorization).take();
    const Units moved = motor_.deliver(ticket);

    occlusion_.observe(ticket.amount(), moved, clock_.now());
    monitor_.reconcile(ticket.authorizationId(), moved);
    return moved;
}

void PumpController::accrueBasal() {
    const SimTime currentTime = clock_.now();

    if (!state_.deliveryPermitted()) {
        // Time spent suspended is time no insulin was owed for; do not accrue a backlog that
        // would all arrive at once on resume.
        basalAccruedTo_ = currentTime;
        return;
    }

    const Units owed = basal_.insulinBetween(basalAccruedTo_, currentTime);
    basalAccruedTo_ = currentTime;
    if (owed <= Units::zero()) {
        return;
    }

    // Basal insulin is deliberately not added to IOB: as defined in this simulator, IOB tracks
    // the still-active portion of prior *boluses*.
    static_cast<void>(deliverThroughSafetyMonitor(DeliveryKind::Basal, owed));
}

void PumpController::runExtendedBolus() {
    if (!extended_.isActive()) {
        return;
    }

    // SAFETY: an extended bolus does not survive a suspension — the remainder is abandoned, not
    // resumed later.
    if (!state_.deliveryPermitted()) {
        extended_.cancel(clock_.now());
        return;
    }

    const Units due = extended_.takeDue(clock_.now());
    if (due <= Units::zero()) {
        return;
    }

    auto delivered = deliverThroughSafetyMonitor(DeliveryKind::ExtendedIncrement, due);
    if (delivered.isOk()) {
        iob_.add(clock_.now(), delivered.value());
    }
}

Result<BolusBreakdown> PumpController::previewBolus(Grams carbs, MgPerDl currentBg) const {
    return calculateBolus(config_.therapy, carbs, currentBg, iob_.iobAt(clock_.now()));
}

Result<Units> PumpController::deliverBolus(Units amount) {
    log_.record(clock_.now(), EventType::BolusRequested, amount.count(), "User requested bolus");

    auto delivered = deliverThroughSafetyMonitor(DeliveryKind::Bolus, amount);
    if (!delivered.isOk()) {
        return delivered;
    }

    iob_.add(clock_.now(), delivered.value());
    evaluateConditions();
    return delivered;
}

Result<Units> PumpController::startExtendedBolus(const ExtendedBolusPlan& plan) {
    if (!state_.deliveryPermitted()) {
        return Error{ErrorCode::DeliveryNotPermitted, "Pump is not delivering in its current mode"};
    }

    auto immediate = extended_.start(plan, clock_.now());
    if (!immediate.isOk()) {
        return immediate;
    }
    if (immediate.value() <= Units::zero()) {
        return Units::zero();
    }

    auto delivered = deliverThroughSafetyMonitor(DeliveryKind::Bolus, immediate.value());
    if (!delivered.isOk()) {
        // The up-front portion was refused, so the deferred portion must not run either.
        extended_.cancel(clock_.now());
        return delivered;
    }

    iob_.add(clock_.now(), delivered.value());
    return delivered;
}

Status PumpController::suspend() {
    auto result = state_.handle(ModeEvent::UserSuspended, clock_.now());
    if (!result.isOk()) {
        return result.error();
    }
    if (extended_.isActive()) {
        extended_.cancel(clock_.now());
    }
    return ok();
}

Status PumpController::resume() {
    auto result = state_.handle(ModeEvent::UserResumed, clock_.now());
    if (!result.isOk()) {
        return result.error();
    }
    basalAccruedTo_ = clock_.now();
    return ok();
}

Status PumpController::selectMode(Mode mode) {
    ModeEvent event = ModeEvent::UserSelectedManual;
    switch (mode) {
    case Mode::Manual:
        event = ModeEvent::UserSelectedManual;
        break;
    case Mode::AutomatedDelivery:
        event = ModeEvent::UserSelectedAutomated;
        break;
    case Mode::Suspended:
        return suspend();
    case Mode::Startup:
        return Error{ErrorCode::InvalidTransition, "Cannot return to startup"};
    }

    auto result = state_.handle(event, clock_.now());
    if (!result.isOk()) {
        return result.error();
    }
    return ok();
}

Status PumpController::acknowledgeAlarm(AlarmCode code) {
    const Status acknowledged = alarms_.acknowledge(code, clock_.now());
    if (!acknowledged.isOk()) {
        return acknowledged;
    }

    if (!alarms_.hasUnacknowledgedAlarm()) {
        static_cast<void>(state_.handle(ModeEvent::AllAlarmsAcknowledged, clock_.now()));
    }
    return ok();
}

Status PumpController::setBasalProfile(BasalProfile profile) {
    // Every segment must clear the rate ceiling before any of the profile takes effect.
    for (const BasalSegment& segment : profile.segments()) {
        const Status rateOk = monitor_.authorizeBasalRate(segment.rate);
        if (!rateOk.isOk()) {
            return rateOk;
        }
    }

    basal_.setProfile(std::move(profile));
    log_.record(clock_.now(), EventType::BasalRateChanged, basal_.rateAt(clock_.now()).count(),
                "Basal profile changed");
    return ok();
}

void PumpController::refillReservoir() {
    reservoir_.fill(config_.reservoirCapacity);
    occlusion_.reset();
    log_.record(clock_.now(), EventType::ReservoirFilled, reservoir_.remaining().count(),
                "Reservoir filled");
}

void PumpController::raiseAndSuspend(AlarmCode code) {
    alarms_.raise(code, clock_.now());
    if (severityOf(code) == Severity::Alarm) {
        // SAFETY: the alarm and the suspension are raised together. There is no window in which
        // an alarm is active but the pump is still delivering.
        static_cast<void>(state_.handle(ModeEvent::AlarmRaised, clock_.now()));
    }
}

void PumpController::evaluateConditions() {
    const SimTime currentTime = clock_.now();

    // Reservoir.
    if (reservoir_.remaining() <= config_.emptyReservoirThreshold) {
        raiseAndSuspend(AlarmCode::ReservoirEmpty);
    } else if (reservoir_.remaining() < config_.lowReservoirThreshold) {
        alarms_.raise(AlarmCode::LowReservoir, currentTime);
    } else if (alarms_.isActive(AlarmCode::LowReservoir)) {
        static_cast<void>(alarms_.clear(AlarmCode::LowReservoir, currentTime));
    }

    // Battery.
    if (battery_.chargeFraction() <= 0.02) {
        raiseAndSuspend(AlarmCode::BatteryDepleted);
    } else if (battery_.chargeFraction() < config_.lowBatteryFraction) {
        alarms_.raise(AlarmCode::LowBattery, currentTime);
    } else if (alarms_.isActive(AlarmCode::LowBattery)) {
        static_cast<void>(alarms_.clear(AlarmCode::LowBattery, currentTime));
    }

    // Line blockage.
    if (occlusion_.isOccluded()) {
        raiseAndSuspend(AlarmCode::Occlusion);
    }

    // Sensor.
    if (!cgm_.signalPresent()) {
        alarms_.raise(AlarmCode::CgmSignalLoss, currentTime);
    } else if (alarms_.isActive(AlarmCode::CgmSignalLoss)) {
        static_cast<void>(alarms_.clear(AlarmCode::CgmSignalLoss, currentTime));
    }

    // SAFETY: backstop. However an alarm came to be active, the pump must not be delivering.
    if (alarms_.hasUnacknowledgedAlarm() && state_.deliveryPermitted()) {
        static_cast<void>(state_.handle(ModeEvent::AlarmRaised, currentTime));
    }
}

PumpStatus PumpController::status() const {
    const SimTime currentTime = clock_.now();
    const hal::CgmSample sample = cgm_.sampleAt(currentTime);

    PumpStatus s;
    s.mode = state_.mode();
    s.now = currentTime;
    s.glucose = sample.value;
    s.glucoseValid = sample.valid;
    s.iob = iob_.iobAt(currentTime);
    s.activeBasalRate =
        state_.deliveryPermitted() ? basal_.rateAt(currentTime) : UnitsPerHour::zero();
    s.reservoirRemaining = reservoir_.remaining();
    s.reservoirCapacity = reservoir_.capacity();
    s.batteryFraction = battery_.chargeFraction();
    s.extendedBolusActive = extended_.isActive();
    s.extendedBolusRemaining = extended_.remaining();
    s.alarmPending = alarms_.hasUnacknowledgedAlarm();
    s.deliveryPermitted = state_.deliveryPermitted();
    return s;
}

} // namespace pump::app
