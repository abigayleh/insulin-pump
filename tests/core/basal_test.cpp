#include "core/delivery/basal_scheduler.h"

#include <gtest/gtest.h>

#include <limits>

namespace pump {
namespace {

TimeOfDay at(std::int64_t hour, std::int64_t minute = 0) {
    auto t = TimeOfDay::of(hour, minute);
    EXPECT_TRUE(t.isOk());
    return t.value();
}

/// 0.8 U/h overnight, 1.2 U/h through the day, 0.9 U/h late evening.
BasalProfile threeSegmentProfile() {
    auto profile = BasalProfile::create({
        BasalSegment{at(0), UnitsPerHour{0.8}},
        BasalSegment{at(6), UnitsPerHour{1.2}},
        BasalSegment{at(22), UnitsPerHour{0.9}},
    });
    EXPECT_TRUE(profile.isOk());
    return std::move(profile).take();
}

// --- Profile validation ------------------------------------------------------------------------

TEST(BasalProfileType, RejectsAnEmptyProfile) {
    const auto result = BasalProfile::create({});
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::InvalidBasalProfile);
}

TEST(BasalProfileType, RejectsAProfileThatDoesNotStartAtMidnight) {
    // SAFETY: a profile starting later would leave a gap with no defined rate.
    const auto result = BasalProfile::create({BasalSegment{at(1), UnitsPerHour{1.0}}});
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::InvalidBasalProfile);
}

TEST(BasalProfileType, RejectsOutOfOrderSegments) {
    const auto result = BasalProfile::create({
        BasalSegment{at(0), UnitsPerHour{1.0}},
        BasalSegment{at(12), UnitsPerHour{1.5}},
        BasalSegment{at(6), UnitsPerHour{0.9}},
    });
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::InvalidBasalProfile);
}

TEST(BasalProfileType, RejectsOverlappingSegments) {
    // Two segments claiming the same instant is an overlap: which rate applies is undefined.
    const auto result = BasalProfile::create({
        BasalSegment{at(0), UnitsPerHour{1.0}},
        BasalSegment{at(6), UnitsPerHour{1.5}},
        BasalSegment{at(6), UnitsPerHour{0.9}},
    });
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::InvalidBasalProfile);
}

TEST(BasalProfileType, RejectsNegativeAndNonFiniteRates) {
    EXPECT_EQ(BasalProfile::create({BasalSegment{at(0), UnitsPerHour{-0.1}}}).error().code(),
              ErrorCode::Negative);
    EXPECT_EQ(BasalProfile::create(
                  {BasalSegment{at(0), UnitsPerHour{std::numeric_limits<double>::quiet_NaN()}}})
                  .error()
                  .code(),
              ErrorCode::NotFinite);
}

TEST(BasalProfileType, AcceptsAZeroRateSegment) {
    // Zero basal is a legitimate instruction, not a malformed profile.
    EXPECT_TRUE(BasalProfile::create({BasalSegment{at(0), UnitsPerHour::zero()}}).isOk());
}

// --- Rate lookup -------------------------------------------------------------------------------

TEST(BasalProfileType, ReturnsTheRateInForceAtEachTime) {
    const BasalProfile profile = threeSegmentProfile();

    EXPECT_EQ(profile.rateAt(at(0)), UnitsPerHour{0.8});
    EXPECT_EQ(profile.rateAt(at(5, 59)), UnitsPerHour{0.8});
    EXPECT_EQ(profile.rateAt(at(6)), UnitsPerHour{1.2}); // boundary belongs to the new segment
    EXPECT_EQ(profile.rateAt(at(21, 59)), UnitsPerHour{1.2});
    EXPECT_EQ(profile.rateAt(at(22)), UnitsPerHour{0.9});
    EXPECT_EQ(profile.rateAt(at(23, 59)), UnitsPerHour{0.9});
}

TEST(BasalProfileType, ReportsTimeUntilTheNextBoundary) {
    const BasalProfile profile = threeSegmentProfile();

    EXPECT_EQ(profile.untilNextBoundary(at(0)), Minutes{360});
    EXPECT_EQ(profile.untilNextBoundary(at(5, 30)), Minutes{30});
    EXPECT_EQ(profile.untilNextBoundary(at(6)), Minutes{960});
    // The final segment runs to midnight.
    EXPECT_EQ(profile.untilNextBoundary(at(23)), Minutes{60});
}

TEST(BasalProfileType, TimeUntilNextBoundaryIsAlwaysPositive) {
    // This is what guarantees the scheduler's walk terminates.
    const BasalProfile profile = threeSegmentProfile();
    for (std::int64_t m = 0; m < kMinutesPerDay; ++m) {
        EXPECT_GT(profile.untilNextBoundary(at(m / 60, m % 60)), Minutes::zero()) << "at " << m;
    }
}

TEST(BasalProfileType, SumsTheDailyTotal) {
    // 0.8 × 6h + 1.2 × 16h + 0.9 × 2h = 4.8 + 19.2 + 1.8
    EXPECT_DOUBLE_EQ(threeSegmentProfile().totalDaily().count(), 25.8);
}

TEST(BasalProfileType, FlatProfileCoversTheWholeDay) {
    const auto profile = BasalProfile::flat(UnitsPerHour{1.0});
    ASSERT_TRUE(profile.isOk());
    EXPECT_DOUBLE_EQ(profile.value().totalDaily().count(), 24.0);
    EXPECT_EQ(profile.value().rateAt(at(13, 37)), UnitsPerHour{1.0});
}

// --- Accumulation over time ----------------------------------------------------------------------

TEST(BasalSchedulerType, AccumulatesWithinASingleSegment) {
    const BasalScheduler scheduler{threeSegmentProfile()};
    EXPECT_DOUBLE_EQ(scheduler.insulinBetween(SimTime{0}, SimTime{60}).count(), 0.8);
    EXPECT_DOUBLE_EQ(scheduler.insulinBetween(SimTime{0}, SimTime{30}).count(), 0.4);
}

TEST(BasalSchedulerType, SplitsASpanAcrossARateChange) {
    // 05:30 → 06:30 is half an hour at 0.8 and half an hour at 1.2.
    const BasalScheduler scheduler{threeSegmentProfile()};
    EXPECT_DOUBLE_EQ(scheduler.insulinBetween(SimTime{330}, SimTime{390}).count(), 1.0);
}

TEST(BasalSchedulerType, HandlesTheMidnightBoundary) {
    // 23:00 → 01:00 the next day is an hour at 0.9 then an hour at 0.8.
    const BasalScheduler scheduler{threeSegmentProfile()};
    EXPECT_DOUBLE_EQ(scheduler.insulinBetween(SimTime{1380}, SimTime{1500}).count(), 1.7);
}

TEST(BasalSchedulerType, AFullDayEqualsTheProfileTotal) {
    const BasalScheduler scheduler{threeSegmentProfile()};
    EXPECT_DOUBLE_EQ(scheduler.insulinBetween(SimTime{0}, SimTime{1440}).count(), 25.8);
}

TEST(BasalSchedulerType, SpansSeveralDaysWithoutDrift) {
    const BasalScheduler scheduler{threeSegmentProfile()};
    EXPECT_DOUBLE_EQ(scheduler.insulinBetween(SimTime{0}, SimTime{3 * 1440}).count(), 3 * 25.8);
}

TEST(BasalSchedulerType, AStartingOffsetDoesNotChangeAFullDaysTotal) {
    const BasalScheduler scheduler{threeSegmentProfile()};
    EXPECT_DOUBLE_EQ(scheduler.insulinBetween(SimTime{500}, SimTime{500 + 1440}).count(), 25.8);
}

TEST(BasalSchedulerType, DeliversNothingForAZeroOrBackwardSpan) {
    // SAFETY: a clock that fails to advance, or steps backwards, must not produce a dose.
    const BasalScheduler scheduler{threeSegmentProfile()};
    EXPECT_EQ(scheduler.insulinBetween(SimTime{100}, SimTime{100}), Units::zero());
    EXPECT_EQ(scheduler.insulinBetween(SimTime{100}, SimTime{40}), Units::zero());
}

TEST(BasalSchedulerType, ReportsTheRateForAPointInSimulatedTime) {
    const BasalScheduler scheduler{threeSegmentProfile()};
    EXPECT_EQ(scheduler.rateAt(SimTime{0}), UnitsPerHour{0.8});
    EXPECT_EQ(scheduler.rateAt(SimTime{7 * 60}), UnitsPerHour{1.2});
    // Same time of day on a later simulated day.
    EXPECT_EQ(scheduler.rateAt(SimTime{1440 + 7 * 60}), UnitsPerHour{1.2});
}

} // namespace
} // namespace pump
