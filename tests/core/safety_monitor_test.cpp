#include "core/safety/safety_monitor.h"

#include <gtest/gtest.h>

#include <limits>
#include <type_traits>

namespace pump {
namespace {

// --- The choke point, proven at compile time -------------------------------------------------
//
// A DeliveryTicket is the only key to the motor, and SafetyMonitor is the only thing that can cut
// one. These assertions are what make "no path may call the HAL directly" a property of the
// program rather than a rule reviewers have to remember.

static_assert(!std::is_constructible_v<DeliveryTicket, Units, DeliveryKind, SimTime, std::uint64_t>,
              "DeliveryTicket must not be constructible outside SafetyMonitor");
static_assert(!std::is_default_constructible_v<DeliveryTicket>,
              "DeliveryTicket must not be default constructible");
static_assert(!std::is_copy_constructible_v<DeliveryTicket>,
              "A ticket must not be copyable — one authorization, one delivery");
static_assert(!std::is_copy_assignable_v<DeliveryTicket>);
static_assert(std::is_move_constructible_v<DeliveryTicket>);

class SafetyMonitorTest : public ::testing::Test {
  protected:
    void SetUp() override {
        ASSERT_TRUE(state.handle(ModeEvent::SelfTestPassed, SimTime{0}).isOk());
        ASSERT_EQ(state.mode(), Mode::Manual);
    }

    static SafetyLimits testLimits() {
        SafetyLimits limits;
        limits.maxSingleBolus = Units{10.0};
        limits.maxBasalRate = UnitsPerHour{3.0};
        limits.maxUnitsPerHour = Units{15.0};
        limits.maxUnitsPerDay = Units{60.0};
        limits.minBolusInterval = Minutes{5};
        return limits;
    }

    Result<DeliveryTicket> bolus(double units, std::int64_t atMinute,
                                 double reservoir = 300.0) {
        DeliveryRequest request;
        request.kind = DeliveryKind::Bolus;
        request.amount = Units{units};
        request.at = SimTime{atMinute};
        return monitor.authorize(request, Units{reservoir});
    }

    /// Delivers successfully or fails the test — for building up a history.
    void mustDeliver(double units, std::int64_t atMinute) {
        auto result = bolus(units, atMinute);
        ASSERT_TRUE(result.isOk()) << "setup bolus rejected: " << result.error().message();
    }

    EventLog log;
    PumpStateMachine state{log};
    SafetyMonitor monitor{testLimits(), state, log};
};

// --- Limit configuration ---------------------------------------------------------------------

TEST_F(SafetyMonitorTest, DefaultLimitsAreInternallyConsistent) {
    EXPECT_TRUE(SafetyLimits{}.validate().isOk());
}

TEST_F(SafetyMonitorTest, RejectsLimitsWhereTheSingleBolusExceedsTheHourlyCeiling) {
    SafetyLimits limits;
    limits.maxSingleBolus = Units{20.0};
    limits.maxUnitsPerHour = Units{15.0};

    const Status result = limits.validate();
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::InvalidTherapySettings);
}

TEST_F(SafetyMonitorTest, RejectsNonPositiveAndNonFiniteLimits) {
    SafetyLimits zeroed;
    zeroed.maxSingleBolus = Units{0.0};
    EXPECT_EQ(zeroed.validate().error().code(), ErrorCode::OutOfRange);

    SafetyLimits infinite;
    infinite.maxSingleBolus = Units{std::numeric_limits<double>::infinity()};
    EXPECT_EQ(infinite.validate().error().code(), ErrorCode::NotFinite);
}

// --- The happy path --------------------------------------------------------------------------

TEST_F(SafetyMonitorTest, AuthorizesAWellFormedBolus) {
    auto result = bolus(3.5, 0);
    ASSERT_TRUE(result.isOk());

    const DeliveryTicket& ticket = result.value();
    EXPECT_EQ(ticket.amount(), Units{3.5});
    EXPECT_EQ(ticket.kind(), DeliveryKind::Bolus);
    EXPECT_EQ(ticket.authorizedAt(), SimTime{0});
    EXPECT_GT(ticket.authorizationId(), 0u);
}

TEST_F(SafetyMonitorTest, WritesTheAuthorizationToTheLogBeforeIssuingTheTicket) {
    // SAFETY: an interruption between authorization and delivery must still leave evidence that
    // insulin was about to move.
    ASSERT_EQ(log.countOf(EventType::BolusAuthorized), 0u);
    auto result = bolus(2.0, 0);
    ASSERT_TRUE(result.isOk());
    EXPECT_EQ(log.countOf(EventType::BolusAuthorized), 1u);
    EXPECT_DOUBLE_EQ(log.lastOf(EventType::BolusAuthorized)->magnitude, 2.0);
}

TEST_F(SafetyMonitorTest, IssuesDistinctAuthorizationIds) {
    auto first = bolus(1.0, 0);
    auto second = bolus(1.0, 10);
    ASSERT_TRUE(first.isOk());
    ASSERT_TRUE(second.isOk());
    EXPECT_NE(first.value().authorizationId(), second.value().authorizationId());
}

// --- Malformed input rejects ------------------------------------------------------------------

TEST_F(SafetyMonitorTest, RejectsNaNDose) {
    auto result = bolus(std::numeric_limits<double>::quiet_NaN(), 0);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::NotFinite);
}

TEST_F(SafetyMonitorTest, RejectsInfiniteDose) {
    auto result = bolus(std::numeric_limits<double>::infinity(), 0);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::NotFinite);
}

TEST_F(SafetyMonitorTest, RejectsNegativeDose) {
    auto result = bolus(-1.0, 0);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::Negative);
}

// --- Each safety limit rejects -----------------------------------------------------------------

TEST_F(SafetyMonitorTest, RejectsABolusAboveTheSingleDoseCeiling) {
    auto result = bolus(10.01, 0);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::ExceedsMaxBolus);
}

TEST_F(SafetyMonitorTest, AcceptsABolusExactlyAtTheSingleDoseCeiling) {
    // Boundary: the limit is inclusive, so exactly-at-max must deliver.
    auto result = bolus(10.0, 0);
    EXPECT_TRUE(result.isOk());
}

TEST_F(SafetyMonitorTest, RejectsASecondBolusInsideTheMinimumInterval) {
    mustDeliver(1.0, 0);

    auto result = bolus(1.0, 4);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::BolusTooSoon);
}

TEST_F(SafetyMonitorTest, AcceptsASecondBolusExactlyAtTheMinimumInterval) {
    mustDeliver(1.0, 0);
    EXPECT_TRUE(bolus(1.0, 5).isOk());
}

TEST_F(SafetyMonitorTest, RejectsADoseLargerThanTheReservoir) {
    auto result = bolus(5.0, 0, /*reservoir=*/4.9);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::InsufficientReservoir);
}

TEST_F(SafetyMonitorTest, AcceptsADoseExactlyEmptyingTheReservoir) {
    EXPECT_TRUE(bolus(5.0, 0, /*reservoir=*/5.0).isOk());
}

TEST_F(SafetyMonitorTest, RejectsAnythingFromAnEmptyReservoir) {
    auto result = bolus(0.05, 0, /*reservoir=*/0.0);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::InsufficientReservoir);
}

TEST_F(SafetyMonitorTest, RejectsADoseThatWouldBreachTheHourlyCeiling) {
    mustDeliver(10.0, 0); // hourly total now 10 of 15

    auto result = bolus(10.0, 10);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::ExceedsHourlyLimit);
}

TEST_F(SafetyMonitorTest, AcceptsADoseExactlyReachingTheHourlyCeiling) {
    mustDeliver(10.0, 0);
    EXPECT_TRUE(bolus(5.0, 10).isOk());
    EXPECT_EQ(monitor.deliveredInLastHour(SimTime{10}), Units{15.0});
}

TEST_F(SafetyMonitorTest, HourlyAllowanceRecoversAsTheWindowSlides) {
    mustDeliver(10.0, 0);
    ASSERT_FALSE(bolus(10.0, 30).isOk());

    // Once the earlier dose falls out of the trailing hour, the allowance is back.
    EXPECT_TRUE(bolus(10.0, 61).isOk());
}

TEST_F(SafetyMonitorTest, RejectsADoseThatWouldBreachTheDailyCeiling) {
    // Six 10 U doses spaced 70 minutes apart: 60 U total, and never more than one in any hour.
    for (std::int64_t i = 0; i < 6; ++i) {
        mustDeliver(10.0, i * 70);
    }
    ASSERT_EQ(monitor.deliveredInLastDay(SimTime{420}), Units{60.0});
    ASSERT_EQ(monitor.deliveredInLastHour(SimTime{420}), Units::zero());

    auto result = bolus(10.0, 420);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::ExceedsDailyLimit);
}

TEST_F(SafetyMonitorTest, RejectsDeliveryWhileSuspended) {
    // SAFETY: the mode check is not advisory. Nothing gets a ticket while suspended.
    ASSERT_TRUE(state.handle(ModeEvent::UserSuspended, SimTime{0}).isOk());

    auto result = bolus(1.0, 1);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::DeliveryNotPermitted);
}

TEST_F(SafetyMonitorTest, RejectsDeliveryAfterAnAlarmSuspendsThePump) {
    ASSERT_TRUE(state.handle(ModeEvent::AlarmRaised, SimTime{0}).isOk());

    auto result = bolus(1.0, 1);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::DeliveryNotPermitted);
}

TEST_F(SafetyMonitorTest, EveryRejectionIsLogged) {
    ASSERT_FALSE(bolus(99.0, 0).isOk());
    ASSERT_FALSE(bolus(-1.0, 10).isOk());

    EXPECT_EQ(log.countOf(EventType::BolusRejected), 2u);
    EXPECT_EQ(log.countOf(EventType::BolusAuthorized), 0u);
}

TEST_F(SafetyMonitorTest, ARejectedDoseIsNotChargedAgainstTheLimits) {
    ASSERT_FALSE(bolus(99.0, 0).isOk());
    EXPECT_EQ(monitor.deliveredInLastHour(SimTime{0}), Units::zero());
}

// --- Basal rate ceiling -------------------------------------------------------------------------

TEST_F(SafetyMonitorTest, RejectsABasalRateAboveTheCeiling) {
    const Status result = monitor.authorizeBasalRate(UnitsPerHour{3.01});
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::ExceedsMaxBasalRate);
}

TEST_F(SafetyMonitorTest, AcceptsABasalRateExactlyAtTheCeiling) {
    EXPECT_TRUE(monitor.authorizeBasalRate(UnitsPerHour{3.0}).isOk());
}

TEST_F(SafetyMonitorTest, RejectsNegativeAndNonFiniteBasalRates) {
    EXPECT_EQ(monitor.authorizeBasalRate(UnitsPerHour{-0.1}).error().code(), ErrorCode::Negative);
    EXPECT_EQ(monitor.authorizeBasalRate(
                     UnitsPerHour{std::numeric_limits<double>::quiet_NaN()}).error().code(),
              ErrorCode::NotFinite);
}

TEST_F(SafetyMonitorTest, AcceptsAZeroBasalRate) {
    // A zero rate is a legitimate instruction, not an error.
    EXPECT_TRUE(monitor.authorizeBasalRate(UnitsPerHour::zero()).isOk());
}

// --- Kind-specific behaviour ---------------------------------------------------------------------

TEST_F(SafetyMonitorTest, BasalTicksAreNotSubjectToTheBolusIntervalOrDoseCeiling) {
    mustDeliver(1.0, 0);

    DeliveryRequest tick;
    tick.kind = DeliveryKind::Basal;
    tick.amount = Units{0.05};
    tick.at = SimTime{1}; // well inside the minimum bolus interval
    EXPECT_TRUE(monitor.authorize(tick, Units{300.0}).isOk());
}

TEST_F(SafetyMonitorTest, BasalTicksStillCountTowardTheHourlyCeiling) {
    DeliveryRequest tick;
    tick.kind = DeliveryKind::Basal;
    tick.amount = Units{14.0};
    tick.at = SimTime{0};
    ASSERT_TRUE(monitor.authorize(tick, Units{300.0}).isOk());

    auto result = bolus(2.0, 1);
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::ExceedsHourlyLimit);
}

// --- Reconciliation --------------------------------------------------------------------------

TEST_F(SafetyMonitorTest, ReconcilingDownwardReleasesUnusedAllowance) {
    auto ticket = bolus(10.0, 0);
    ASSERT_TRUE(ticket.isOk());
    ASSERT_EQ(monitor.deliveredInLastHour(SimTime{0}), Units{10.0});

    // The motor stopped early — only 4 U actually moved.
    monitor.reconcile(ticket.value().authorizationId(), Units{4.0});
    EXPECT_EQ(monitor.deliveredInLastHour(SimTime{0}), Units{4.0});
}

TEST_F(SafetyMonitorTest, ReconcilingUpwardIsIgnored) {
    // SAFETY: a motor claiming it delivered more than was authorized must not be able to raise
    // its own ceiling. The conservative figure stands.
    auto ticket = bolus(5.0, 0);
    ASSERT_TRUE(ticket.isOk());

    monitor.reconcile(ticket.value().authorizationId(), Units{50.0});
    EXPECT_EQ(monitor.deliveredInLastHour(SimTime{0}), Units{5.0});
}

TEST_F(SafetyMonitorTest, ReconcilingAnUnknownAuthorizationIsHarmless) {
    mustDeliver(5.0, 0);
    monitor.reconcile(9999, Units{1.0});
    EXPECT_EQ(monitor.deliveredInLastHour(SimTime{0}), Units{5.0});
}

TEST_F(SafetyMonitorTest, ReconcilingWithANonFiniteAmountIsIgnored) {
    auto ticket = bolus(5.0, 0);
    ASSERT_TRUE(ticket.isOk());

    monitor.reconcile(ticket.value().authorizationId(),
                      Units{std::numeric_limits<double>::quiet_NaN()});
    EXPECT_EQ(monitor.deliveredInLastHour(SimTime{0}), Units{5.0});
}

} // namespace
} // namespace pump
