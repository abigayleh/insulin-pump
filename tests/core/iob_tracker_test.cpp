#include "core/delivery/iob_tracker.h"

#include <gtest/gtest.h>

#include <limits>

namespace pump {
namespace {

// --- Model validation ------------------------------------------------------------------------

TEST(InsulinModelType, RejectsNonPositiveDurationOrPeak) {
    EXPECT_EQ(InsulinModel::create(Minutes::zero(), Minutes{75}).error().code(),
              ErrorCode::OutOfRange);
    EXPECT_EQ(InsulinModel::create(Minutes{300}, Minutes::zero()).error().code(),
              ErrorCode::OutOfRange);
    EXPECT_EQ(InsulinModel::create(Minutes{-300}, Minutes{75}).error().code(),
              ErrorCode::OutOfRange);
}

TEST(InsulinModelType, RejectsAPeakAtOrBeyondHalfTheDuration) {
    // The curve's time constant is undefined at exactly half and negative beyond it.
    EXPECT_EQ(InsulinModel::create(Minutes{300}, Minutes{150}).error().code(),
              ErrorCode::OutOfRange);
    EXPECT_EQ(InsulinModel::create(Minutes{300}, Minutes{200}).error().code(),
              ErrorCode::OutOfRange);
    EXPECT_TRUE(InsulinModel::create(Minutes{300}, Minutes{149}).isOk());
}

TEST(InsulinModelType, RapidActingUsesTheExpectedParameters) {
    const InsulinModel model = InsulinModel::rapidActing();
    EXPECT_EQ(model.duration(), Minutes{300});
    EXPECT_EQ(model.peak(), Minutes{75});
}

// --- Decay curve -----------------------------------------------------------------------------

TEST(InsulinModelType, AllInsulinIsOnBoardAtTheMomentOfDelivery) {
    EXPECT_DOUBLE_EQ(InsulinModel::rapidActing().remainingFraction(Minutes::zero()), 1.0);
}

TEST(InsulinModelType, NothingRemainsBeforeDelivery) {
    // A negative elapsed time can only come from a clock stepping backwards; treat the dose as
    // fully present rather than inventing extra activity.
    EXPECT_DOUBLE_EQ(InsulinModel::rapidActing().remainingFraction(Minutes{-30}), 1.0);
}

TEST(InsulinModelType, NothingRemainsAtOrAfterTheDuration) {
    // SAFETY: exactly zero at DIA is what lets doses retire. A residue that never quite decays
    // would suppress every future correction by a growing amount.
    const InsulinModel model = InsulinModel::rapidActing();
    EXPECT_DOUBLE_EQ(model.remainingFraction(Minutes{300}), 0.0);
    EXPECT_DOUBLE_EQ(model.remainingFraction(Minutes{301}), 0.0);
    EXPECT_DOUBLE_EQ(model.remainingFraction(Minutes{100000}), 0.0);
}

TEST(InsulinModelType, DecaysMonotonicallyAndStaysInRange) {
    const InsulinModel model = InsulinModel::rapidActing();
    double previous = 1.0;
    for (std::int64_t t = 0; t <= 300; t += 5) {
        const double fraction = model.remainingFraction(Minutes{t});
        EXPECT_GE(fraction, 0.0) << "at t=" << t;
        EXPECT_LE(fraction, 1.0) << "at t=" << t;
        EXPECT_LE(fraction, previous) << "curve increased at t=" << t;
        previous = fraction;
    }
}

TEST(InsulinModelType, MostInsulinRemainsBeforeThePeak) {
    const InsulinModel model = InsulinModel::rapidActing();
    EXPECT_GT(model.remainingFraction(Minutes{75}), 0.5);
    EXPECT_LT(model.remainingFraction(Minutes{250}), 0.1);
}

// --- Tracking --------------------------------------------------------------------------------

class IOBTrackerTest : public ::testing::Test {
  protected:
    IOBTracker tracker{InsulinModel::rapidActing()};
};

TEST_F(IOBTrackerTest, NoDosesMeansNoInsulinOnBoard) {
    EXPECT_EQ(tracker.iobAt(SimTime{0}), Units::zero());
    EXPECT_EQ(tracker.activeDoses(), 0u);
}

TEST_F(IOBTrackerTest, AFreshDoseIsEntirelyOnBoard) {
    tracker.add(SimTime{0}, Units{5.0});
    EXPECT_DOUBLE_EQ(tracker.iobAt(SimTime{0}).count(), 5.0);
}

TEST_F(IOBTrackerTest, ADoseIsFullyRetiredAfterTheDuration) {
    tracker.add(SimTime{0}, Units{5.0});
    EXPECT_EQ(tracker.iobAt(SimTime{300}), Units::zero());
}

TEST_F(IOBTrackerTest, InsulinOnBoardFallsOverTime) {
    tracker.add(SimTime{0}, Units{5.0});

    const Units atOneHour = tracker.iobAt(SimTime{60});
    const Units atThreeHours = tracker.iobAt(SimTime{180});
    EXPECT_LT(atOneHour, Units{5.0});
    EXPECT_LT(atThreeHours, atOneHour);
    EXPECT_GT(atThreeHours, Units::zero());
}

TEST_F(IOBTrackerTest, SeveralDosesSum) {
    tracker.add(SimTime{0}, Units{2.0});
    tracker.add(SimTime{0}, Units{3.0});
    EXPECT_DOUBLE_EQ(tracker.iobAt(SimTime{0}).count(), 5.0);

    // Two doses an hour apart: the older one has decayed further than the newer.
    IOBTracker staggered{InsulinModel::rapidActing()};
    staggered.add(SimTime{0}, Units{4.0});
    staggered.add(SimTime{60}, Units{4.0});
    const Units combined = staggered.iobAt(SimTime{60});
    EXPECT_GT(combined, Units{4.0});
    EXPECT_LT(combined, Units{8.0});
}

TEST_F(IOBTrackerTest, IgnoresDosesThatCannotContribute) {
    tracker.add(SimTime{0}, Units::zero());
    tracker.add(SimTime{0}, Units{-3.0});
    tracker.add(SimTime{0}, Units{std::numeric_limits<double>::quiet_NaN()});
    tracker.add(SimTime{0}, Units{std::numeric_limits<double>::infinity()});

    EXPECT_EQ(tracker.activeDoses(), 0u);
    EXPECT_EQ(tracker.iobAt(SimTime{0}), Units::zero());
}

TEST_F(IOBTrackerTest, NoDoseEverProducesNegativeInsulinOnBoard) {
    tracker.add(SimTime{0}, Units{8.0});
    for (std::int64_t t = 0; t <= 600; t += 10) {
        EXPECT_GE(tracker.iobAt(SimTime{t}), Units::zero()) << "at t=" << t;
    }
}

TEST_F(IOBTrackerTest, PruningDropsRetiredDosesWithoutChangingTheResult) {
    tracker.add(SimTime{0}, Units{5.0});
    tracker.add(SimTime{200}, Units{3.0});
    ASSERT_EQ(tracker.activeDoses(), 2u);

    const Units before = tracker.iobAt(SimTime{400});
    tracker.prune(SimTime{400});

    EXPECT_EQ(tracker.activeDoses(), 1u); // the t=0 dose has fully decayed
    EXPECT_EQ(tracker.iobAt(SimTime{400}), before);
}

TEST_F(IOBTrackerTest, PruningAtTheExactDurationRetiresTheDose) {
    tracker.add(SimTime{0}, Units{5.0});
    tracker.prune(SimTime{300});
    EXPECT_EQ(tracker.activeDoses(), 0u);
}

TEST_F(IOBTrackerTest, ClearRemovesEverything) {
    tracker.add(SimTime{0}, Units{5.0});
    tracker.clear();
    EXPECT_EQ(tracker.activeDoses(), 0u);
    EXPECT_EQ(tracker.iobAt(SimTime{0}), Units::zero());
}

} // namespace
} // namespace pump
