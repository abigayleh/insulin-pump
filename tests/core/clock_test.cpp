#include "core/time/clock.h"

#include <gtest/gtest.h>

namespace pump {
namespace {

TEST(SimTimeType, AddsAndSubtractsDurations) {
    const SimTime t{100};
    EXPECT_EQ((t + Minutes{30}).minutesSinceEpoch(), 130);
    EXPECT_EQ((t - Minutes{30}).minutesSinceEpoch(), 70);
}

TEST(SimTimeType, DifferenceOfTwoPointsIsADuration) {
    EXPECT_EQ(SimTime{500} - SimTime{200}, Minutes{300});
    EXPECT_EQ(SimTime{200} - SimTime{500}, Minutes{-300});
}

TEST(TimeOfDayType, RejectsOutOfRangeComponents) {
    EXPECT_FALSE(TimeOfDay::of(24, 0).isOk());
    EXPECT_FALSE(TimeOfDay::of(-1, 0).isOk());
    EXPECT_FALSE(TimeOfDay::of(0, 60).isOk());
    EXPECT_FALSE(TimeOfDay::of(0, -1).isOk());
    EXPECT_EQ(TimeOfDay::of(24, 0).error().code(), ErrorCode::OutOfRange);
}

TEST(TimeOfDayType, AcceptsTheBoundaries) {
    ASSERT_TRUE(TimeOfDay::of(0, 0).isOk());
    ASSERT_TRUE(TimeOfDay::of(23, 59).isOk());
    EXPECT_EQ(TimeOfDay::of(23, 59).value().minutesSinceMidnight(), 1439);
}

TEST(TimeOfDayType, DecomposesIntoHourAndMinute) {
    const TimeOfDay t = TimeOfDay::of(7, 45).value();
    EXPECT_EQ(t.hour(), 7);
    EXPECT_EQ(t.minute(), 45);
    EXPECT_EQ(t.minutesSinceMidnight(), 465);
}

TEST(TimeOfDayType, ProjectsSimTimeOntoTheDial) {
    EXPECT_EQ(TimeOfDay::from(SimTime{0}).minutesSinceMidnight(), 0);
    EXPECT_EQ(TimeOfDay::from(SimTime{90}).minutesSinceMidnight(), 90);
}

TEST(TimeOfDayType, WrapsAtMidnight) {
    // Exactly one day on is midnight again, not 24:00.
    EXPECT_EQ(TimeOfDay::from(SimTime{1440}).minutesSinceMidnight(), 0);
    EXPECT_EQ(TimeOfDay::from(SimTime{1441}).minutesSinceMidnight(), 1);
    EXPECT_EQ(TimeOfDay::from(SimTime{1439}).minutesSinceMidnight(), 1439);
    // Several days on still lands correctly.
    EXPECT_EQ(TimeOfDay::from(SimTime{5 * 1440 + 615}).minutesSinceMidnight(), 615);
}

TEST(TimeOfDayType, WrapsCorrectlyForNegativeEpochs) {
    // A negative epoch must not produce a negative time of day.
    EXPECT_EQ(TimeOfDay::from(SimTime{-1}).minutesSinceMidnight(), 1439);
    EXPECT_EQ(TimeOfDay::from(SimTime{-1440}).minutesSinceMidnight(), 0);
    EXPECT_EQ(TimeOfDay::from(SimTime{-1441}).minutesSinceMidnight(), 1439);
}

TEST(ManualClockType, StartsWhereToldAndMovesOnlyWhenAdvanced) {
    ManualClock clock{SimTime{60}};
    EXPECT_EQ(clock.now(), SimTime{60});

    clock.advance(Minutes{15});
    EXPECT_EQ(clock.now(), SimTime{75});

    clock.advance(Minutes::zero());
    EXPECT_EQ(clock.now(), SimTime{75});

    clock.setTo(SimTime{0});
    EXPECT_EQ(clock.now(), SimTime{0});
}

} // namespace
} // namespace pump
