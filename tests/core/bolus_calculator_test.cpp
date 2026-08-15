#include "core/delivery/bolus_calculator.h"

#include <gtest/gtest.h>

#include <limits>

namespace pump {
namespace {

/// ICR 10 g/U, CF 50 (mg/dL)/U, target 110 mg/dL.
TherapySettings settings() {
    TherapySettings s;
    s.icr = GramsPerUnit{10.0};
    s.correctionFactor = MgPerDlPerUnit{50.0};
    s.targetBg = MgPerDl{110.0};
    return s;
}

// --- Settings validation ---------------------------------------------------------------------

TEST(TherapySettingsType, DefaultsAreValid) {
    EXPECT_TRUE(TherapySettings{}.validate().isOk());
}

TEST(TherapySettingsType, RejectsDivisorsThatAreZeroOrNegative) {
    TherapySettings zeroIcr = settings();
    zeroIcr.icr = GramsPerUnit::zero();
    EXPECT_EQ(zeroIcr.validate().error().code(), ErrorCode::InvalidTherapySettings);

    TherapySettings zeroCf = settings();
    zeroCf.correctionFactor = MgPerDlPerUnit::zero();
    EXPECT_EQ(zeroCf.validate().error().code(), ErrorCode::InvalidTherapySettings);

    TherapySettings negativeIcr = settings();
    negativeIcr.icr = GramsPerUnit{-10.0};
    EXPECT_EQ(negativeIcr.validate().error().code(), ErrorCode::InvalidTherapySettings);
}

TEST(TherapySettingsType, RejectsNonPositiveTarget) {
    TherapySettings s = settings();
    s.targetBg = MgPerDl::zero();
    EXPECT_EQ(s.validate().error().code(), ErrorCode::InvalidTherapySettings);
}

TEST(TherapySettingsType, RejectsNonFiniteSettings) {
    TherapySettings s = settings();
    s.correctionFactor = MgPerDlPerUnit{std::numeric_limits<double>::infinity()};
    EXPECT_EQ(s.validate().error().code(), ErrorCode::NotFinite);
}

// --- The formula ------------------------------------------------------------------------------

TEST(BolusCalculator, CarbsOnlyAtTarget) {
    // 60 g ÷ 10 g/U = 6 U, no correction needed.
    const auto result = calculateBolus(settings(), Grams{60.0}, MgPerDl{110.0}, Units::zero());
    ASSERT_TRUE(result.isOk());

    const BolusBreakdown& b = result.value();
    EXPECT_EQ(b.carbPortion, Units{6.0});
    EXPECT_EQ(b.correctionPortion, Units::zero());
    EXPECT_EQ(b.recommended, Units{6.0});
    EXPECT_FALSE(b.clampedAtZero);
}

TEST(BolusCalculator, CorrectionOnlyAboveTarget) {
    // (210 − 110) ÷ 50 = 2 U.
    const auto result = calculateBolus(settings(), Grams::zero(), MgPerDl{210.0}, Units::zero());
    ASSERT_TRUE(result.isOk());
    EXPECT_EQ(result.value().carbPortion, Units::zero());
    EXPECT_EQ(result.value().correctionPortion, Units{2.0});
    EXPECT_EQ(result.value().recommended, Units{2.0});
}

TEST(BolusCalculator, CombinesCarbsCorrectionAndIob) {
    // 6 U carbs + 2 U correction − 3 U on board = 5 U.
    const auto result = calculateBolus(settings(), Grams{60.0}, MgPerDl{210.0}, Units{3.0});
    ASSERT_TRUE(result.isOk());

    const BolusBreakdown& b = result.value();
    EXPECT_EQ(b.carbPortion, Units{6.0});
    EXPECT_EQ(b.correctionPortion, Units{2.0});
    EXPECT_EQ(b.iobSubtracted, Units{3.0});
    EXPECT_EQ(b.recommended, Units{5.0});
}

TEST(BolusCalculator, CorrectionIsNegativeBelowTarget) {
    // 30 g = 3 U, and (60 − 110) ÷ 50 = −1 U, so 2 U.
    const auto result = calculateBolus(settings(), Grams{30.0}, MgPerDl{60.0}, Units::zero());
    ASSERT_TRUE(result.isOk());
    EXPECT_EQ(result.value().correctionPortion, Units{-1.0});
    EXPECT_EQ(result.value().recommended, Units{2.0});
}

// --- Clamping ----------------------------------------------------------------------------------

TEST(BolusCalculator, ClampsToZeroWhenIobExceedsTheRequirement) {
    // SAFETY: a negative recommendation has no physical meaning — insulin cannot be withdrawn.
    // It must clamp, not propagate.
    const auto result = calculateBolus(settings(), Grams{10.0}, MgPerDl{120.0}, Units{10.0});
    ASSERT_TRUE(result.isOk());

    const BolusBreakdown& b = result.value();
    EXPECT_EQ(b.recommended, Units::zero());
    EXPECT_TRUE(b.clampedAtZero);
    // The underlying terms are still reported honestly, so the UI can explain the zero.
    EXPECT_EQ(b.carbPortion, Units{1.0});
    EXPECT_EQ(b.iobSubtracted, Units{10.0});
}

TEST(BolusCalculator, ClampsToZeroWellBelowTargetWithNoCarbs) {
    const auto result = calculateBolus(settings(), Grams::zero(), MgPerDl{55.0}, Units::zero());
    ASSERT_TRUE(result.isOk());
    EXPECT_EQ(result.value().recommended, Units::zero());
    EXPECT_TRUE(result.value().clampedAtZero);
}

TEST(BolusCalculator, NeverRecommendsANegativeDose) {
    for (double bg = 20.0; bg <= 400.0; bg += 10.0) {
        for (double iob = 0.0; iob <= 12.0; iob += 2.0) {
            const auto result = calculateBolus(settings(), Grams{20.0}, MgPerDl{bg}, Units{iob});
            ASSERT_TRUE(result.isOk());
            EXPECT_GE(result.value().recommended, Units::zero())
                << "bg=" << bg << " iob=" << iob;
        }
    }
}

// --- Input rejection ------------------------------------------------------------------------------

TEST(BolusCalculator, RejectsNonFiniteInputs) {
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double inf = std::numeric_limits<double>::infinity();

    EXPECT_EQ(calculateBolus(settings(), Grams{nan}, MgPerDl{110.0}, Units::zero()).error().code(),
              ErrorCode::NotFinite);
    EXPECT_EQ(calculateBolus(settings(), Grams{10.0}, MgPerDl{inf}, Units::zero()).error().code(),
              ErrorCode::NotFinite);
    EXPECT_EQ(calculateBolus(settings(), Grams{10.0}, MgPerDl{110.0}, Units{nan}).error().code(),
              ErrorCode::NotFinite);
}

TEST(BolusCalculator, RejectsNegativeCarbsAndNegativeIob) {
    EXPECT_EQ(
        calculateBolus(settings(), Grams{-10.0}, MgPerDl{110.0}, Units::zero()).error().code(),
        ErrorCode::Negative);
    EXPECT_EQ(
        calculateBolus(settings(), Grams{10.0}, MgPerDl{110.0}, Units{-1.0}).error().code(),
        ErrorCode::Negative);
}

TEST(BolusCalculator, RejectsANonPositiveGlucoseReading) {
    EXPECT_EQ(
        calculateBolus(settings(), Grams{10.0}, MgPerDl::zero(), Units::zero()).error().code(),
        ErrorCode::OutOfRange);
    EXPECT_EQ(
        calculateBolus(settings(), Grams{10.0}, MgPerDl{-50.0}, Units::zero()).error().code(),
        ErrorCode::OutOfRange);
}

TEST(BolusCalculator, RejectsInvalidSettingsBeforeCalculating) {
    TherapySettings broken = settings();
    broken.icr = GramsPerUnit::zero();

    const auto result = calculateBolus(broken, Grams{60.0}, MgPerDl{110.0}, Units::zero());
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::InvalidTherapySettings);
}

TEST(BolusCalculator, AcceptsAZeroCarbZeroIobRequestAtTarget) {
    const auto result = calculateBolus(settings(), Grams::zero(), MgPerDl{110.0}, Units::zero());
    ASSERT_TRUE(result.isOk());
    EXPECT_EQ(result.value().recommended, Units::zero());
    EXPECT_FALSE(result.value().clampedAtZero);
}

} // namespace
} // namespace pump
