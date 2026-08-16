#include "core/units/duration.h"
#include "core/units/quantity.h"

#include <gtest/gtest.h>

#include <limits>
#include <type_traits>

namespace pump {
namespace {

// --- Type safety, proven at compile time -----------------------------------------------------
//
// These assertions are the point of the units layer. They fail the build, not a test run.

template <typename A, typename B, typename = void>
struct CanAdd : std::false_type {};

template <typename A, typename B>
struct CanAdd<A, B, std::void_t<decltype(std::declval<A>() + std::declval<B>())>> : std::true_type {
};

template <typename A, typename B, typename = void>
struct CanDivide : std::false_type {};

template <typename A, typename B>
struct CanDivide<A, B, std::void_t<decltype(std::declval<A>() / std::declval<B>())>>
    : std::true_type {};

// A naked double is not a clinical quantity: deliverBolus(3.5) must not compile.
static_assert(!std::is_convertible_v<double, Units>, "Units must not be implicitly constructible");
static_assert(!std::is_convertible_v<double, Grams>, "Grams must not be implicitly constructible");
static_assert(std::is_constructible_v<Units, double>, "Units{3.5} must remain available");

// Dimensions do not mix.
static_assert(CanAdd<Units, Units>::value);
static_assert(!CanAdd<Units, Grams>::value, "Adding carbs to insulin must not compile");
static_assert(!CanAdd<MgPerDl, Units>::value, "Adding glucose to insulin must not compile");

// The bolus formula's two halves are the only divisions that yield Units.
static_assert(std::is_same_v<decltype(Grams{} / GramsPerUnit{}), Units>);
static_assert(std::is_same_v<decltype(MgPerDl{} / MgPerDlPerUnit{}), Units>);
static_assert(!CanDivide<Grams, MgPerDlPerUnit>::value, "Carbs ÷ correction factor is nonsense");
static_assert(!CanDivide<MgPerDl, GramsPerUnit>::value, "Glucose ÷ ICR is nonsense");

// --- Arithmetic ------------------------------------------------------------------------------

TEST(Quantity, DefaultConstructsToZero) {
    EXPECT_EQ(Units{}, Units::zero());
    EXPECT_DOUBLE_EQ(Units{}.count(), 0.0);
}

TEST(Quantity, AddsAndSubtractsWithinDimension) {
    EXPECT_EQ(Units{2.0} + Units{3.0}, Units{5.0});
    EXPECT_EQ(Units{5.0} - Units{3.0}, Units{2.0});
    EXPECT_EQ(-Units{2.5}, Units{-2.5});
}

TEST(Quantity, ScalesByDimensionlessFactor) {
    EXPECT_EQ(Units{2.0} * 3.0, Units{6.0});
    EXPECT_EQ(3.0 * Units{2.0}, Units{6.0});
    EXPECT_EQ(Units{6.0} / 3.0, Units{2.0});
}

TEST(Quantity, SameDimensionDivisionYieldsRatio) {
    EXPECT_DOUBLE_EQ(Units{6.0} / Units{2.0}, 3.0);
}

TEST(Quantity, Compares) {
    EXPECT_LT(Units{1.0}, Units{2.0});
    EXPECT_GT(Units{2.0}, Units{1.0});
    EXPECT_LE(Units{2.0}, Units{2.0});
    EXPECT_GE(Units{2.0}, Units{2.0});
    EXPECT_NE(Units{1.0}, Units{2.0});
}

TEST(Quantity, ClampsToRange) {
    EXPECT_EQ(clampTo(Units{5.0}, Units{1.0}, Units{3.0}), Units{3.0});
    EXPECT_EQ(clampTo(Units{0.0}, Units{1.0}, Units{3.0}), Units{1.0});
    EXPECT_EQ(clampTo(Units{2.0}, Units{1.0}, Units{3.0}), Units{2.0});
}

// --- Dimensional conversions -----------------------------------------------------------------

TEST(Dimensions, CarbPortionIsCarbsOverIcr) {
    // 60 g of carbohydrate at an ICR of 10 g/U requires 6 U.
    EXPECT_EQ(Grams{60.0} / GramsPerUnit{10.0}, Units{6.0});
}

TEST(Dimensions, CorrectionPortionIsGlucoseDeltaOverCorrectionFactor) {
    // 50 mg/dL above target at a CF of 50 (mg/dL)/U requires 1 U.
    EXPECT_EQ(MgPerDl{50.0} / MgPerDlPerUnit{50.0}, Units{1.0});
}

TEST(Dimensions, CorrectionPortionIsNegativeBelowTarget) {
    EXPECT_EQ(MgPerDl{-40.0} / MgPerDlPerUnit{40.0}, Units{-1.0});
}

TEST(Dimensions, DoseTimesCorrectionFactorPredictsGlucoseDrop) {
    EXPECT_EQ(Units{2.0} * MgPerDlPerUnit{45.0}, MgPerDl{90.0});
}

TEST(Dimensions, BasalRateOverTimeAccumulatesInsulin) {
    EXPECT_DOUBLE_EQ((UnitsPerHour{1.2} * Minutes{30}).count(), 0.6);
    EXPECT_DOUBLE_EQ((Minutes{60} * UnitsPerHour{0.85}).count(), 0.85);
    EXPECT_DOUBLE_EQ((UnitsPerHour{1.0} * Minutes::zero()).count(), 0.0);
}

// --- Validated construction ------------------------------------------------------------------

TEST(Checked, AcceptsFiniteNonNegative) {
    const auto r = checked<UnitsTag>(3.5);
    ASSERT_TRUE(r.isOk());
    EXPECT_EQ(r.value(), Units{3.5});
}

TEST(Checked, AcceptsZero) {
    EXPECT_TRUE(checked<UnitsTag>(0.0).isOk());
}

TEST(Checked, RejectsNegative) {
    const auto r = checked<UnitsTag>(-0.1);
    ASSERT_FALSE(r.isOk());
    EXPECT_EQ(r.error().code(), ErrorCode::Negative);
}

TEST(Checked, RejectsNaN) {
    const auto r = checked<UnitsTag>(std::numeric_limits<double>::quiet_NaN());
    ASSERT_FALSE(r.isOk());
    EXPECT_EQ(r.error().code(), ErrorCode::NotFinite);
}

TEST(Checked, RejectsInfinity) {
    EXPECT_EQ(checked<UnitsTag>(std::numeric_limits<double>::infinity()).error().code(),
              ErrorCode::NotFinite);
    EXPECT_EQ(checked<UnitsTag>(-std::numeric_limits<double>::infinity()).error().code(),
              ErrorCode::NotFinite);
}

TEST(CheckedSigned, PermitsNegativeButNotNaN) {
    const auto negative = checkedSigned<MgPerDlTag>(-25.0);
    ASSERT_TRUE(negative.isOk());
    EXPECT_EQ(negative.value(), MgPerDl{-25.0});

    EXPECT_FALSE(checkedSigned<MgPerDlTag>(std::numeric_limits<double>::quiet_NaN()).isOk());
}

// --- Duration --------------------------------------------------------------------------------

TEST(MinutesType, ConvertsFromHours) {
    EXPECT_EQ(Minutes::fromHours(3), Minutes{180});
    EXPECT_DOUBLE_EQ(Minutes{90}.hours(), 1.5);
}

TEST(MinutesType, ArithmeticIsExact) {
    EXPECT_EQ(Minutes{45} + Minutes{75}, Minutes{120});
    EXPECT_EQ(Minutes{45} - Minutes{75}, Minutes{-30});
    EXPECT_EQ(Minutes{15} * 4, Minutes{60});
}

} // namespace
} // namespace pump
