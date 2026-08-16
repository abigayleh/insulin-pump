#include "core/safety/occlusion_detector.h"

#include <gtest/gtest.h>

#include <limits>

namespace pump {
namespace {

TEST(OcclusionDetectorType, StartsClear) {
    const OcclusionDetector detector{Units{0.5}};
    EXPECT_FALSE(detector.isOccluded());
    EXPECT_EQ(detector.cumulativeShortfall(), Units::zero());
}

TEST(OcclusionDetectorType, FullDeliveryRaisesNoSuspicion) {
    OcclusionDetector detector{Units{0.5}};
    for (std::int64_t t = 0; t < 20; ++t) {
        detector.observe(Units{0.1}, Units{0.1}, SimTime{t});
    }
    EXPECT_FALSE(detector.isOccluded());
    EXPECT_EQ(detector.cumulativeShortfall(), Units::zero());
}

TEST(OcclusionDetectorType, ShortfallAccumulates) {
    OcclusionDetector detector{Units{0.5}};
    detector.observe(Units{1.0}, Units{0.9}, SimTime{0});
    EXPECT_DOUBLE_EQ(detector.cumulativeShortfall().count(), 0.1);

    detector.observe(Units{1.0}, Units{0.8}, SimTime{5});
    EXPECT_DOUBLE_EQ(detector.cumulativeShortfall().count(), 0.3);
    EXPECT_FALSE(detector.isOccluded());
}

TEST(OcclusionDetectorType, TripsOnceTheShortfallReachesTheThreshold) {
    OcclusionDetector detector{Units{0.5}};
    detector.observe(Units{1.0}, Units{0.5}, SimTime{0});
    EXPECT_TRUE(detector.isOccluded());
}

TEST(OcclusionDetectorType, ATotalBlockageTripsQuickly) {
    OcclusionDetector detector{Units{0.5}};
    for (std::int64_t t = 0; t < 6 && !detector.isOccluded(); ++t) {
        detector.observe(Units{0.1}, Units::zero(), SimTime{t});
    }
    EXPECT_TRUE(detector.isOccluded());
}

TEST(OcclusionDetectorType, ASuccessfulDeliveryClearsEarlierSuspicion) {
    // The line is demonstrably moving, so accumulated doubt is discarded rather than left to
    // ripen into a false alarm.
    OcclusionDetector detector{Units{0.5}};
    detector.observe(Units{1.0}, Units{0.8}, SimTime{0});
    ASSERT_GT(detector.cumulativeShortfall(), Units::zero());

    detector.observe(Units{1.0}, Units{1.0}, SimTime{5});
    EXPECT_EQ(detector.cumulativeShortfall(), Units::zero());
    EXPECT_FALSE(detector.isOccluded());
}

TEST(OcclusionDetectorType, OverDeliveryIsNotTreatedAsShortfall) {
    OcclusionDetector detector{Units{0.5}};
    detector.observe(Units{1.0}, Units{1.5}, SimTime{0});
    EXPECT_EQ(detector.cumulativeShortfall(), Units::zero());
}

TEST(OcclusionDetectorType, CommandingNothingIsNotEvidenceOfAnything) {
    OcclusionDetector detector{Units{0.5}};
    detector.observe(Units::zero(), Units::zero(), SimTime{0});
    EXPECT_EQ(detector.cumulativeShortfall(), Units::zero());
}

TEST(OcclusionDetectorType, AnUnreadableDeliveryReportCountsAgainstTheLine) {
    // SAFETY: a motor that cannot say what it delivered is not evidence that delivery worked.
    OcclusionDetector detector{Units{0.5}};
    detector.observe(Units{1.0}, Units{std::numeric_limits<double>::quiet_NaN()}, SimTime{0});
    EXPECT_TRUE(detector.isOccluded());
}

TEST(OcclusionDetectorType, ResetClearsTheAccumulator) {
    OcclusionDetector detector{Units{0.5}};
    detector.observe(Units{1.0}, Units::zero(), SimTime{0});
    ASSERT_TRUE(detector.isOccluded());

    detector.reset();
    EXPECT_FALSE(detector.isOccluded());
    EXPECT_EQ(detector.cumulativeShortfall(), Units::zero());
}

TEST(OcclusionDetectorType, RecordsWhenItLastLooked) {
    OcclusionDetector detector{Units{0.5}};
    detector.observe(Units{0.1}, Units{0.1}, SimTime{42});
    EXPECT_EQ(detector.lastObservedAt(), SimTime{42});
}

} // namespace
} // namespace pump
