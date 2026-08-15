#include "core/delivery/extended_bolus.h"

#include <gtest/gtest.h>

#include <limits>

namespace pump {
namespace {

class ExtendedBolusTest : public ::testing::Test {
  protected:
    /// 6 U total, half now and half spread over two hours.
    static ExtendedBolusPlan plan() {
        ExtendedBolusPlan p;
        p.total = Units{6.0};
        p.immediateFraction = 0.5;
        p.duration = Minutes{120};
        return p;
    }

    EventLog log;
    ExtendedBolus extended{log};
};

// --- Plan validation ---------------------------------------------------------------------------

TEST_F(ExtendedBolusTest, RejectsANonPositiveTotal) {
    ExtendedBolusPlan p = plan();
    p.total = Units::zero();
    EXPECT_EQ(p.validate().error().code(), ErrorCode::OutOfRange);

    p.total = Units{-1.0};
    EXPECT_EQ(p.validate().error().code(), ErrorCode::OutOfRange);
}

TEST_F(ExtendedBolusTest, RejectsAFractionOutsideZeroToOne) {
    ExtendedBolusPlan p = plan();
    p.immediateFraction = 1.5;
    EXPECT_EQ(p.validate().error().code(), ErrorCode::OutOfRange);

    p.immediateFraction = -0.1;
    EXPECT_EQ(p.validate().error().code(), ErrorCode::OutOfRange);
}

TEST_F(ExtendedBolusTest, RejectsANonPositiveDuration) {
    ExtendedBolusPlan p = plan();
    p.duration = Minutes::zero();
    EXPECT_EQ(p.validate().error().code(), ErrorCode::OutOfRange);
}

TEST_F(ExtendedBolusTest, RejectsNonFinitePlans) {
    ExtendedBolusPlan p = plan();
    p.total = Units{std::numeric_limits<double>::quiet_NaN()};
    EXPECT_EQ(p.validate().error().code(), ErrorCode::NotFinite);

    ExtendedBolusPlan q = plan();
    q.immediateFraction = std::numeric_limits<double>::infinity();
    EXPECT_EQ(q.validate().error().code(), ErrorCode::NotFinite);
}

// --- Starting ------------------------------------------------------------------------------------

TEST_F(ExtendedBolusTest, StartReturnsTheImmediatePortionAndSpreadsTheRest) {
    const auto immediate = extended.start(plan(), SimTime{0});
    ASSERT_TRUE(immediate.isOk());

    EXPECT_EQ(immediate.value(), Units{3.0});
    EXPECT_EQ(extended.extendedTotal(), Units{3.0});
    EXPECT_EQ(extended.remaining(), Units{3.0});
    EXPECT_TRUE(extended.isActive());
    EXPECT_EQ(extended.endsAt(), SimTime{120});
    EXPECT_EQ(log.countOf(EventType::ExtendedBolusStarted), 1u);
}

TEST_F(ExtendedBolusTest, StartingASecondBolusWhileOneIsRunningIsRejected) {
    ASSERT_TRUE(extended.start(plan(), SimTime{0}).isOk());

    const auto second = extended.start(plan(), SimTime{10});
    ASSERT_FALSE(second.isOk());
    EXPECT_EQ(second.error().code(), ErrorCode::AlreadyInProgress);
    // The running bolus is untouched.
    EXPECT_EQ(extended.extendedTotal(), Units{3.0});
}

TEST_F(ExtendedBolusTest, AnInvalidPlanDoesNotStartAnything) {
    ExtendedBolusPlan bad = plan();
    bad.duration = Minutes{-30};

    ASSERT_FALSE(extended.start(bad, SimTime{0}).isOk());
    EXPECT_FALSE(extended.isActive());
    EXPECT_EQ(log.countOf(EventType::ExtendedBolusStarted), 0u);
}

// --- Accrual --------------------------------------------------------------------------------------

TEST_F(ExtendedBolusTest, NothingIsDueBeforeAnyTimeHasPassed) {
    ASSERT_TRUE(extended.start(plan(), SimTime{0}).isOk());
    EXPECT_EQ(extended.takeDue(SimTime{0}), Units::zero());
}

TEST_F(ExtendedBolusTest, AccruesLinearlyOverTheDuration) {
    ASSERT_TRUE(extended.start(plan(), SimTime{0}).isOk());

    // Halfway through: half of the 3 U extended portion.
    EXPECT_DOUBLE_EQ(extended.takeDue(SimTime{60}).count(), 1.5);
    EXPECT_DOUBLE_EQ(extended.remaining().count(), 1.5);
}

TEST_F(ExtendedBolusTest, EachIncrementIsReturnedExactlyOnce) {
    ASSERT_TRUE(extended.start(plan(), SimTime{0}).isOk());

    EXPECT_DOUBLE_EQ(extended.takeDue(SimTime{60}).count(), 1.5);
    // Calling again at the same instant must not hand out the same insulin twice.
    EXPECT_EQ(extended.takeDue(SimTime{60}), Units::zero());
    EXPECT_DOUBLE_EQ(extended.takeDue(SimTime{90}).count(), 0.75);
}

TEST_F(ExtendedBolusTest, IrregularTicksDeliverTheSameTotal) {
    // SAFETY: owed-to-date arithmetic rather than per-tick accumulation, so a missed or uneven
    // tick cannot drift the total away from what was authorized.
    ASSERT_TRUE(extended.start(plan(), SimTime{0}).isOk());

    Units delivered = Units::zero();
    for (std::int64_t t : {7, 13, 41, 42, 99, 100, 119, 120}) {
        delivered += extended.takeDue(SimTime{t});
    }
    EXPECT_DOUBLE_EQ(delivered.count(), 3.0);
}

TEST_F(ExtendedBolusTest, ASingleLateTickStillDeliversTheWholeRemainder) {
    ASSERT_TRUE(extended.start(plan(), SimTime{0}).isOk());
    EXPECT_DOUBLE_EQ(extended.takeDue(SimTime{500}).count(), 3.0);
    EXPECT_FALSE(extended.isActive());
}

TEST_F(ExtendedBolusTest, CompletesAtTheEndOfTheDuration) {
    ASSERT_TRUE(extended.start(plan(), SimTime{0}).isOk());
    ASSERT_DOUBLE_EQ(extended.takeDue(SimTime{60}).count(), 1.5);

    EXPECT_DOUBLE_EQ(extended.takeDue(SimTime{120}).count(), 1.5);
    EXPECT_FALSE(extended.isActive());
    EXPECT_EQ(extended.remaining(), Units::zero());
    EXPECT_EQ(log.countOf(EventType::ExtendedBolusCompleted), 1u);
}

TEST_F(ExtendedBolusTest, NothingAccruesOnceComplete) {
    ASSERT_TRUE(extended.start(plan(), SimTime{0}).isOk());
    ASSERT_DOUBLE_EQ(extended.takeDue(SimTime{120}).count(), 3.0);

    EXPECT_EQ(extended.takeDue(SimTime{180}), Units::zero());
}

TEST_F(ExtendedBolusTest, AnEntirelyImmediateBolusLeavesNothingToSpread) {
    ExtendedBolusPlan p = plan();
    p.immediateFraction = 1.0;

    const auto immediate = extended.start(p, SimTime{0});
    ASSERT_TRUE(immediate.isOk());
    EXPECT_EQ(immediate.value(), Units{6.0});
    EXPECT_EQ(extended.extendedTotal(), Units::zero());
    EXPECT_EQ(extended.takeDue(SimTime{60}), Units::zero());
}

TEST_F(ExtendedBolusTest, AnEntirelyDeferredBolusSpreadsTheWholeAmount) {
    ExtendedBolusPlan p = plan();
    p.immediateFraction = 0.0;

    const auto immediate = extended.start(p, SimTime{0});
    ASSERT_TRUE(immediate.isOk());
    EXPECT_EQ(immediate.value(), Units::zero());
    EXPECT_EQ(extended.extendedTotal(), Units{6.0});
    EXPECT_DOUBLE_EQ(extended.takeDue(SimTime{120}).count(), 6.0);
}

TEST_F(ExtendedBolusTest, ABackwardClockAccruesNothing) {
    ASSERT_TRUE(extended.start(plan(), SimTime{60}).isOk());
    EXPECT_EQ(extended.takeDue(SimTime{30}), Units::zero());
}

// --- Cancellation ----------------------------------------------------------------------------------

TEST_F(ExtendedBolusTest, CancellingAbandonsTheRemainder) {
    // SAFETY: an extended bolus does not survive a suspension. The undelivered remainder is
    // dropped rather than resumed later, when the user may have forgotten it was running.
    ASSERT_TRUE(extended.start(plan(), SimTime{0}).isOk());
    ASSERT_DOUBLE_EQ(extended.takeDue(SimTime{60}).count(), 1.5);

    extended.cancel(SimTime{60});

    EXPECT_FALSE(extended.isActive());
    EXPECT_EQ(extended.takeDue(SimTime{120}), Units::zero());
    EXPECT_EQ(log.countOf(EventType::ExtendedBolusCancelled), 1u);
    EXPECT_DOUBLE_EQ(log.lastOf(EventType::ExtendedBolusCancelled)->magnitude, 1.5);
}

TEST_F(ExtendedBolusTest, CancellingWhenNothingIsRunningIsHarmless) {
    extended.cancel(SimTime{10});
    EXPECT_EQ(log.countOf(EventType::ExtendedBolusCancelled), 0u);
}

TEST_F(ExtendedBolusTest, ANewBolusCanStartAfterCancellation) {
    ASSERT_TRUE(extended.start(plan(), SimTime{0}).isOk());
    extended.cancel(SimTime{30});

    EXPECT_TRUE(extended.start(plan(), SimTime{40}).isOk());
    EXPECT_TRUE(extended.isActive());
}

} // namespace
} // namespace pump
