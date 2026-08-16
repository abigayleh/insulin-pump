#include "hal/simulated_devices.h"

#include "core/safety/safety_monitor.h"

#include <gtest/gtest.h>

#include <limits>

namespace pump::hal {
namespace {

// --- Reservoir -------------------------------------------------------------------------------

TEST(SimulatedReservoirType, StartsFull) {
    const SimulatedReservoir reservoir{Units{300.0}};
    EXPECT_EQ(reservoir.remaining(), Units{300.0});
    EXPECT_EQ(reservoir.capacity(), Units{300.0});
}

TEST(SimulatedReservoirType, WithdrawalReducesTheContents) {
    SimulatedReservoir reservoir{Units{300.0}};
    EXPECT_EQ(reservoir.withdraw(Units{10.0}), Units{10.0});
    EXPECT_EQ(reservoir.remaining(), Units{290.0});
}

TEST(SimulatedReservoirType, CannotWithdrawMoreThanItHolds) {
    // SAFETY: the reservoir never reports moving insulin it did not have, and never goes below
    // empty.
    SimulatedReservoir reservoir{Units{5.0}};
    EXPECT_EQ(reservoir.withdraw(Units{8.0}), Units{5.0});
    EXPECT_EQ(reservoir.remaining(), Units::zero());

    EXPECT_EQ(reservoir.withdraw(Units{1.0}), Units::zero());
    EXPECT_EQ(reservoir.remaining(), Units::zero());
}

TEST(SimulatedReservoirType, IgnoresNonsenseWithdrawals) {
    SimulatedReservoir reservoir{Units{300.0}};
    EXPECT_EQ(reservoir.withdraw(Units{-5.0}), Units::zero());
    EXPECT_EQ(reservoir.withdraw(Units{std::numeric_limits<double>::quiet_NaN()}), Units::zero());
    EXPECT_EQ(reservoir.remaining(), Units{300.0});
}

TEST(SimulatedReservoirType, FillingIsCappedAtCapacity) {
    SimulatedReservoir reservoir{Units{300.0}};
    reservoir.withdraw(Units{50.0});
    reservoir.fill(Units{1000.0});
    EXPECT_EQ(reservoir.remaining(), Units{300.0});
}

// --- Battery ---------------------------------------------------------------------------------

TEST(SimulatedBatteryType, StartsFullyCharged) {
    EXPECT_DOUBLE_EQ(SimulatedBattery{}.chargeFraction(), 1.0);
}

TEST(SimulatedBatteryType, DrainsOverTime) {
    SimulatedBattery battery{10.0}; // 10 % per hour
    battery.drain(Minutes{60});
    EXPECT_DOUBLE_EQ(battery.chargeFraction(), 0.9);
}

TEST(SimulatedBatteryType, NeverFallsBelowEmpty) {
    SimulatedBattery battery{10.0};
    battery.drain(Minutes{60 * 100});
    EXPECT_DOUBLE_EQ(battery.chargeFraction(), 0.0);
}

TEST(SimulatedBatteryType, IgnoresZeroAndBackwardTime) {
    SimulatedBattery battery{10.0};
    battery.drain(Minutes::zero());
    battery.drain(Minutes{-600});
    EXPECT_DOUBLE_EQ(battery.chargeFraction(), 1.0);
}

TEST(SimulatedBatteryType, ChargeIsClampedIntoRange) {
    SimulatedBattery battery;
    battery.setChargeFraction(5.0);
    EXPECT_DOUBLE_EQ(battery.chargeFraction(), 1.0);

    battery.setChargeFraction(-1.0);
    EXPECT_DOUBLE_EQ(battery.chargeFraction(), 0.0);

    battery.setChargeFraction(std::numeric_limits<double>::quiet_NaN());
    EXPECT_DOUBLE_EQ(battery.chargeFraction(), 0.0); // unchanged
}

// --- Motor -----------------------------------------------------------------------------------

class SimulatedMotorTest : public ::testing::Test {
  protected:
    void SetUp() override {
        ASSERT_TRUE(state.handle(ModeEvent::SelfTestPassed, SimTime{0}).isOk());
    }

    /// The only legitimate way to obtain a ticket is through the safety monitor.
    DeliveryTicket ticketFor(double units, std::int64_t atMinute = 0) {
        DeliveryRequest request;
        request.kind = DeliveryKind::Bolus;
        request.amount = Units{units};
        request.at = SimTime{atMinute};
        auto authorization = monitor.authorize(request, reservoir.remaining());
        PUMP_ENSURE(authorization.isOk(), "test setup failed to obtain a ticket");
        return std::move(authorization).take();
    }

    EventLog log;
    PumpStateMachine state{log};
    SafetyMonitor monitor{SafetyLimits{}, state, log};
    SimulatedReservoir reservoir{Units{300.0}};
    SimulatedMotor motor{reservoir, log};
};

TEST_F(SimulatedMotorTest, DeliversTheAuthorizedAmountAndLogsIt) {
    const Units moved = motor.deliver(ticketFor(3.0));

    EXPECT_EQ(moved, Units{3.0});
    EXPECT_EQ(reservoir.remaining(), Units{297.0});
    EXPECT_EQ(log.countOf(EventType::BolusDelivered), 1u);
    EXPECT_DOUBLE_EQ(log.lastOf(EventType::BolusDelivered)->magnitude, 3.0);
}

TEST_F(SimulatedMotorTest, APartiallyBlockedLineMovesLessThanCommanded) {
    motor.setDeliveryEfficiency(0.5);
    const Units moved = motor.deliver(ticketFor(4.0));

    EXPECT_EQ(moved, Units{2.0});
    EXPECT_EQ(reservoir.remaining(), Units{298.0});
}

TEST_F(SimulatedMotorTest, ATotallyBlockedLineMovesNothing) {
    motor.setDeliveryEfficiency(0.0);
    EXPECT_EQ(motor.deliver(ticketFor(4.0)), Units::zero());
    EXPECT_EQ(reservoir.remaining(), Units{300.0});
}

TEST_F(SimulatedMotorTest, EfficiencyIsClampedIntoRange) {
    motor.setDeliveryEfficiency(3.0);
    EXPECT_DOUBLE_EQ(motor.deliveryEfficiency(), 1.0);

    motor.setDeliveryEfficiency(-1.0);
    EXPECT_DOUBLE_EQ(motor.deliveryEfficiency(), 0.0);
}

TEST_F(SimulatedMotorTest, TracksTheRunningTotal) {
    // Spaced past the minimum bolus interval, or the second request would never be authorized.
    motor.deliver(ticketFor(2.0, 0));
    motor.deliver(ticketFor(3.0, 10));
    EXPECT_EQ(motor.totalDelivered(), Units{5.0});
}

// --- CGM -------------------------------------------------------------------------------------

TEST(ScriptedCgmSourceType, IsDeterministicForAGivenSeed) {
    // A scenario that replays differently is worthless as a regression test.
    const ScriptedCgmSource a{7u};
    const ScriptedCgmSource b{7u};
    for (std::int64_t t = 0; t < 1440; t += 5) {
        EXPECT_EQ(a.sampleAt(SimTime{t}).value, b.sampleAt(SimTime{t}).value) << "at t=" << t;
    }
}

TEST(ScriptedCgmSourceType, DifferentSeedsProduceDifferentTraces) {
    const ScriptedCgmSource a{1u};
    const ScriptedCgmSource b{2u};
    bool anyDifference = false;
    for (std::int64_t t = 0; t < 1440; t += 5) {
        if (a.sampleAt(SimTime{t}).value != b.sampleAt(SimTime{t}).value) {
            anyDifference = true;
            break;
        }
    }
    EXPECT_TRUE(anyDifference);
}

TEST(ScriptedCgmSourceType, StaysWithinAPlausibleSensorRange) {
    const ScriptedCgmSource source{3u};
    for (std::int64_t t = 0; t < 1440 * 3; t += 5) {
        const CgmSample sample = source.sampleAt(SimTime{t});
        EXPECT_GE(sample.value, MgPerDl{40.0}) << "at t=" << t;
        EXPECT_LE(sample.value, MgPerDl{400.0}) << "at t=" << t;
    }
}

TEST(ScriptedCgmSourceType, RepeatsAcrossDays) {
    const ScriptedCgmSource source{5u};
    EXPECT_EQ(source.sampleAt(SimTime{500}).value, source.sampleAt(SimTime{500 + 1440}).value);
}

TEST(ScriptedCgmSourceType, ReportsSamplesAsInvalidWhenTheSignalIsLost) {
    ScriptedCgmSource source{1u};
    ASSERT_TRUE(source.sampleAt(SimTime{0}).valid);

    source.setSignalPresent(false);
    const CgmSample sample = source.sampleAt(SimTime{0});
    EXPECT_FALSE(sample.valid);
    EXPECT_FALSE(source.signalPresent());
}

} // namespace
} // namespace pump::hal
