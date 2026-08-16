#include "app/pump_controller.h"

#include <gtest/gtest.h>

namespace pump::app {
namespace {

BasalProfile flatProfile(double rate = 1.0) {
    auto profile = BasalProfile::flat(UnitsPerHour{rate});
    PUMP_ENSURE(profile.isOk(), "test profile is invalid");
    return std::move(profile).take();
}

PumpConfiguration testConfig() {
    PumpConfiguration config;
    config.startTime = SimTime{6 * 60};
    config.reservoirCapacity = Units{300.0};
    return config;
}

/// Advances a controller by `minutes`, in the 5-minute steps the UI uses.
void advance(PumpController& controller, std::int64_t minutes) {
    for (std::int64_t i = 0; i < minutes / 5; ++i) {
        controller.tick(Minutes{5});
    }
}

/// End-to-end behaviour of the assembled pump: the safety rules holding across the real wiring,
/// not just inside the individual classes.
class PumpControllerTest : public ::testing::Test {
  protected:
    void SetUp() override { controller.start(); }

    void run(std::int64_t minutes) { advance(controller, minutes); }

    PumpController controller{testConfig(), flatProfile()};
};

// --- Startup ---------------------------------------------------------------------------------

TEST_F(PumpControllerTest, ComesUpInManualModeAndLogsIt) {
    const PumpStatus status = controller.status();
    EXPECT_EQ(status.mode, Mode::Manual);
    EXPECT_TRUE(status.deliveryPermitted);
    EXPECT_EQ(controller.log().countOf(EventType::PumpStarted), 1u);
}

TEST_F(PumpControllerTest, StartsWithAFullReservoirAndNoInsulinOnBoard) {
    const PumpStatus status = controller.status();
    EXPECT_EQ(status.reservoirRemaining, Units{300.0});
    EXPECT_EQ(status.iob, Units::zero());
}

// --- Basal delivery --------------------------------------------------------------------------

TEST_F(PumpControllerTest, DeliversBasalAsTimePasses) {
    run(60); // one hour at 1.0 U/h

    const PumpStatus status = controller.status();
    EXPECT_NEAR(status.reservoirRemaining.count(), 299.0, 1e-9);
    EXPECT_EQ(controller.log().countOf(EventType::BasalDelivered), 12u);
}

TEST_F(PumpControllerTest, BasalDoesNotContributeToInsulinOnBoard) {
    // As defined in this simulator, IOB tracks the still-active portion of prior boluses.
    run(120);
    EXPECT_EQ(controller.status().iob, Units::zero());
}

// --- Bolus delivery --------------------------------------------------------------------------

TEST_F(PumpControllerTest, DeliversARequestedBolusAndPutsItOnBoard) {
    const auto delivered = controller.deliverBolus(Units{4.0});
    ASSERT_TRUE(delivered.isOk());
    EXPECT_EQ(delivered.value(), Units{4.0});

    const PumpStatus status = controller.status();
    EXPECT_EQ(status.iob, Units{4.0});
    EXPECT_EQ(status.reservoirRemaining, Units{296.0});
    EXPECT_EQ(controller.log().countOf(EventType::BolusDelivered), 1u);
}

TEST_F(PumpControllerTest, ABolusAboveTheCeilingIsRefusedAndNothingMoves) {
    const Units before = controller.status().reservoirRemaining;

    const auto result = controller.deliverBolus(Units{99.0});
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::ExceedsMaxBolus);

    EXPECT_EQ(controller.status().reservoirRemaining, before);
    EXPECT_EQ(controller.status().iob, Units::zero());
    EXPECT_EQ(controller.log().countOf(EventType::BolusRejected), 1u);
    EXPECT_EQ(controller.log().countOf(EventType::BolusDelivered), 0u);
}

TEST_F(PumpControllerTest, PreviewSubtractsInsulinAlreadyOnBoard) {
    const auto before = controller.previewBolus(Grams{60.0}, MgPerDl{210.0});
    ASSERT_TRUE(before.isOk());

    ASSERT_TRUE(controller.deliverBolus(Units{3.0}).isOk());

    const auto after = controller.previewBolus(Grams{60.0}, MgPerDl{210.0});
    ASSERT_TRUE(after.isOk());
    EXPECT_EQ(after.value().iobSubtracted, Units{3.0});
    EXPECT_LT(after.value().recommended, before.value().recommended);
}

TEST_F(PumpControllerTest, PreviewDeliversNothingByItself) {
    const Units before = controller.status().reservoirRemaining;
    ASSERT_TRUE(controller.previewBolus(Grams{100.0}, MgPerDl{300.0}).isOk());
    EXPECT_EQ(controller.status().reservoirRemaining, before);
}

// --- Suspension ------------------------------------------------------------------------------

TEST_F(PumpControllerTest, SuspendingStopsBasalDelivery) {
    ASSERT_TRUE(controller.suspend().isOk());
    const Units before = controller.status().reservoirRemaining;

    run(60);

    EXPECT_EQ(controller.status().reservoirRemaining, before);
    EXPECT_FALSE(controller.status().deliveryPermitted);
}

TEST_F(PumpControllerTest, TimeSpentSuspendedDoesNotArriveAsABacklogOnResume) {
    // SAFETY: an hour of missed basal must not be delivered all at once the moment the pump
    // resumes.
    ASSERT_TRUE(controller.suspend().isOk());
    run(120);
    ASSERT_TRUE(controller.resume().isOk());

    const Units atResume = controller.status().reservoirRemaining;
    run(5);

    // One tick's worth only.
    EXPECT_NEAR((atResume - controller.status().reservoirRemaining).count(), 1.0 / 12.0, 1e-9);
}

TEST_F(PumpControllerTest, ABolusIsRefusedWhileSuspended) {
    ASSERT_TRUE(controller.suspend().isOk());

    const auto result = controller.deliverBolus(Units{2.0});
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::DeliveryNotPermitted);
}

TEST_F(PumpControllerTest, ResumingRestoresDelivery) {
    ASSERT_TRUE(controller.suspend().isOk());
    ASSERT_TRUE(controller.resume().isOk());

    EXPECT_TRUE(controller.status().deliveryPermitted);
    EXPECT_TRUE(controller.deliverBolus(Units{1.0}).isOk());
}

// --- Alarms and fail-safe behaviour ----------------------------------------------------------

TEST_F(PumpControllerTest, ABlockedLineRaisesAnOcclusionAlarmAndSuspends) {
    controller.setDeliveryEfficiency(0.0);
    run(120);

    EXPECT_TRUE(controller.alarms().isActive(AlarmCode::Occlusion));
    EXPECT_EQ(controller.status().mode, Mode::Suspended);
    EXPECT_FALSE(controller.status().deliveryPermitted);
    EXPECT_TRUE(controller.status().alarmPending);
}

TEST_F(PumpControllerTest, DeliveryCannotResumeUntilTheAlarmIsAcknowledged) {
    controller.setDeliveryEfficiency(0.0);
    run(120);
    ASSERT_TRUE(controller.status().alarmPending);

    const Status refused = controller.resume();
    ASSERT_FALSE(refused.isOk());
    EXPECT_EQ(refused.error().code(), ErrorCode::AlarmActive);

    ASSERT_TRUE(controller.acknowledgeAlarm(AlarmCode::Occlusion).isOk());
    // Acknowledging alone does not restart therapy...
    EXPECT_EQ(controller.status().mode, Mode::Suspended);
    // ...but it does unblock the explicit resume.
    controller.setDeliveryEfficiency(1.0);
    EXPECT_TRUE(controller.resume().isOk());
    EXPECT_EQ(controller.status().mode, Mode::Manual);
}

// These two use a small cartridge and drain it with basal alone. Draining a 300 U reservoir with
// boluses is not possible — the daily ceiling binds long before the cartridge does.

TEST(PumpControllerReservoirTest, ALowReservoirRaisesAnAlertWithoutStoppingDelivery) {
    PumpConfiguration config = testConfig();
    config.reservoirCapacity = Units{25.0};
    config.lowReservoirThreshold = Units{20.0};

    PumpController controller{config, flatProfile(1.0)};
    controller.start();
    ASSERT_FALSE(controller.alarms().isActive(AlarmCode::LowReservoir));

    advance(controller, 6 * 60); // 6 U of basal leaves 19 U

    EXPECT_TRUE(controller.alarms().isActive(AlarmCode::LowReservoir));
    EXPECT_EQ(severityOf(AlarmCode::LowReservoir), Severity::Alert);
    // An alert must not interrupt delivery.
    EXPECT_TRUE(controller.status().deliveryPermitted);
    EXPECT_FALSE(controller.status().alarmPending);
}

TEST(PumpControllerReservoirTest, AnEmptyReservoirRaisesAnAlarmAndSuspends) {
    PumpConfiguration config = testConfig();
    config.reservoirCapacity = Units{5.0};
    config.lowReservoirThreshold = Units{2.0};

    PumpController controller{config, flatProfile(1.0)};
    controller.start();

    advance(controller, 8 * 60); // more basal than the cartridge holds

    EXPECT_TRUE(controller.alarms().isActive(AlarmCode::ReservoirEmpty));
    EXPECT_EQ(controller.status().mode, Mode::Suspended);
    EXPECT_FALSE(controller.status().deliveryPermitted);
    EXPECT_TRUE(controller.status().alarmPending);
}

TEST(PumpControllerReservoirTest, TheEmptyAlarmFiresDespiteAResidualVolume) {
    // The safety monitor refuses any dose larger than what remains, so the cartridge can never
    // actually reach zero. The alarm must key off the residual threshold instead.
    PumpConfiguration config = testConfig();
    config.reservoirCapacity = Units{5.0};
    config.emptyReservoirThreshold = Units{0.5};

    PumpController controller{config, flatProfile(1.0)};
    controller.start();
    advance(controller, 8 * 60);

    EXPECT_GT(controller.status().reservoirRemaining, Units::zero());
    EXPECT_LE(controller.status().reservoirRemaining, Units{0.5});
    EXPECT_TRUE(controller.alarms().isActive(AlarmCode::ReservoirEmpty));
}

TEST_F(PumpControllerTest, LosingTheCgmSignalIsAnAlertNotAnAlarm) {
    controller.setCgmSignalPresent(false);
    run(10);

    EXPECT_TRUE(controller.alarms().isActive(AlarmCode::CgmSignalLoss));
    EXPECT_FALSE(controller.status().glucoseValid);
    // An alert must not interrupt delivery.
    EXPECT_TRUE(controller.status().deliveryPermitted);
    EXPECT_FALSE(controller.status().alarmPending);
}

TEST_F(PumpControllerTest, TheCgmAlertClearsWhenTheSignalReturns) {
    controller.setCgmSignalPresent(false);
    run(10);
    ASSERT_TRUE(controller.alarms().isActive(AlarmCode::CgmSignalLoss));

    controller.setCgmSignalPresent(true);
    run(10);
    EXPECT_FALSE(controller.alarms().isActive(AlarmCode::CgmSignalLoss));
}

TEST_F(PumpControllerTest, ADepletedBatteryRaisesAnAlarmAndSuspends) {
    controller.setBatteryFraction(0.0);
    run(5);

    EXPECT_TRUE(controller.alarms().isActive(AlarmCode::BatteryDepleted));
    EXPECT_EQ(controller.status().mode, Mode::Suspended);
}

// --- Extended bolus --------------------------------------------------------------------------

TEST_F(PumpControllerTest, AnExtendedBolusDeliversTheImmediatePortionUpFront) {
    ExtendedBolusPlan plan;
    plan.total = Units{6.0};
    plan.immediateFraction = 0.5;
    plan.duration = Minutes{120};

    const auto immediate = controller.startExtendedBolus(plan);
    ASSERT_TRUE(immediate.isOk());
    EXPECT_EQ(immediate.value(), Units{3.0});
    EXPECT_TRUE(controller.status().extendedBolusActive);
}

TEST_F(PumpControllerTest, AnExtendedBolusDeliversTheRestOverItsDuration) {
    ExtendedBolusPlan plan;
    plan.total = Units{6.0};
    plan.immediateFraction = 0.5;
    plan.duration = Minutes{120};
    ASSERT_TRUE(controller.startExtendedBolus(plan).isOk());

    const Units atStart = controller.status().reservoirRemaining;
    run(120);

    EXPECT_FALSE(controller.status().extendedBolusActive);
    EXPECT_EQ(controller.log().countOf(EventType::ExtendedBolusCompleted), 1u);

    // The whole 6 U arrived: 3 U up front, 3 U spread over the two hours, plus 2 U of basal.
    // (`atStart` is captured after the immediate portion, so 3 U of bolus remain to come.)
    EXPECT_NEAR((atStart - controller.status().reservoirRemaining).count(), 5.0, 1e-9);

    // IOB is lower than the amount delivered, because the earliest insulin has already decayed.
    const Units iob = controller.status().iob;
    EXPECT_GT(iob, Units{3.0});
    EXPECT_LT(iob, Units{6.0});
}

TEST_F(PumpControllerTest, SuspendingCancelsAnExtendedBolusRatherThanResumingItLater) {
    // SAFETY: the undelivered remainder is abandoned. Insulin must not arrive later from a dose
    // the user may have forgotten was running.
    ExtendedBolusPlan plan;
    plan.total = Units{6.0};
    plan.immediateFraction = 0.5;
    plan.duration = Minutes{120};
    ASSERT_TRUE(controller.startExtendedBolus(plan).isOk());

    run(30);
    ASSERT_TRUE(controller.suspend().isOk());
    EXPECT_FALSE(controller.status().extendedBolusActive);
    EXPECT_EQ(controller.log().countOf(EventType::ExtendedBolusCancelled), 1u);

    ASSERT_TRUE(controller.resume().isOk());
    run(120);
    EXPECT_FALSE(controller.status().extendedBolusActive);
}

TEST_F(PumpControllerTest, AnExtendedBolusIsRefusedWhileSuspended) {
    ASSERT_TRUE(controller.suspend().isOk());

    ExtendedBolusPlan plan;
    plan.total = Units{6.0};
    const auto result = controller.startExtendedBolus(plan);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::DeliveryNotPermitted);
}

// --- Mode and configuration ------------------------------------------------------------------

TEST_F(PumpControllerTest, SwitchesToAutomatedDeliveryAndBack) {
    ASSERT_TRUE(controller.selectMode(Mode::AutomatedDelivery).isOk());
    EXPECT_EQ(controller.status().mode, Mode::AutomatedDelivery);
    EXPECT_TRUE(controller.status().deliveryPermitted);

    ASSERT_TRUE(controller.selectMode(Mode::Manual).isOk());
    EXPECT_EQ(controller.status().mode, Mode::Manual);
}

TEST_F(PumpControllerTest, RejectsABasalProfileThatBreachesTheRateCeiling) {
    auto excessive = BasalProfile::flat(UnitsPerHour{99.0});
    ASSERT_TRUE(excessive.isOk());

    const Status result = controller.setBasalProfile(std::move(excessive).take());
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::ExceedsMaxBasalRate);
    // The previous profile is still in force.
    EXPECT_EQ(controller.basalProfile().rateAt(TimeOfDay::of(12, 0).value()), UnitsPerHour{1.0});
}

TEST_F(PumpControllerTest, AcceptsAValidBasalProfileChange) {
    auto replacement = BasalProfile::flat(UnitsPerHour{2.0});
    ASSERT_TRUE(replacement.isOk());

    ASSERT_TRUE(controller.setBasalProfile(std::move(replacement).take()).isOk());
    EXPECT_EQ(controller.basalProfile().rateAt(TimeOfDay::of(12, 0).value()), UnitsPerHour{2.0});
    EXPECT_EQ(controller.log().countOf(EventType::BasalRateChanged), 1u);
}

TEST_F(PumpControllerTest, RefillingRestoresTheReservoirAndClearsSuspicionOfOcclusion) {
    controller.setDeliveryEfficiency(0.0);
    run(120);
    ASSERT_TRUE(controller.occlusion().isOccluded());

    controller.refillReservoir();
    EXPECT_EQ(controller.status().reservoirRemaining, Units{300.0});
    EXPECT_FALSE(controller.occlusion().isOccluded());
    EXPECT_EQ(controller.log().countOf(EventType::ReservoirFilled), 1u);
}

// --- The audit trail -------------------------------------------------------------------------

TEST_F(PumpControllerTest, AuthorizationIsRecordedBeforeDelivery) {
    // SAFETY: reconstructing what the device did depends on intent being written first.
    ASSERT_TRUE(controller.deliverBolus(Units{2.0}).isOk());

    const std::vector<EventRecord>& records = controller.log().records();
    std::size_t authorizedAt = 0;
    std::size_t deliveredAt = 0;
    for (std::size_t i = 0; i < records.size(); ++i) {
        if (records[i].type == EventType::BolusAuthorized) {
            authorizedAt = i;
        }
        if (records[i].type == EventType::BolusDelivered) {
            deliveredAt = i;
        }
    }
    EXPECT_LT(authorizedAt, deliveredAt);
}

TEST_F(PumpControllerTest, TheLogOnlyEverGrows) {
    const std::size_t afterStart = controller.log().size();
    run(30);
    const std::size_t afterRunning = controller.log().size();
    ASSERT_GT(afterRunning, afterStart);

    ASSERT_TRUE(controller.suspend().isOk());
    run(30);
    EXPECT_GE(controller.log().size(), afterRunning);
}

} // namespace
} // namespace pump::app
