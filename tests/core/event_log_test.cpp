#include "core/log/event_log.h"

#include <gtest/gtest.h>

#include <type_traits>

namespace pump {
namespace {

// The log is append-only by construction: there is no member that removes or rewrites an entry.
// `records()` hands back a const reference, so a caller cannot reach in and edit history either.
static_assert(std::is_same_v<decltype(std::declval<const EventLog&>().records()),
                             const std::vector<EventRecord>&>);

TEST(EventLogType, StartsEmpty) {
    const EventLog log;
    EXPECT_EQ(log.size(), 0u);
}

TEST(EventLogType, AssignsMonotonicSequenceNumbers) {
    EventLog log;
    log.record(SimTime{0}, EventType::PumpStarted);
    log.record(SimTime{5}, EventType::BolusRequested, 2.5);
    log.record(SimTime{6}, EventType::BolusDelivered, 2.5);

    ASSERT_EQ(log.size(), 3u);
    EXPECT_EQ(log.at(0).sequence, 1u);
    EXPECT_EQ(log.at(1).sequence, 2u);
    EXPECT_EQ(log.at(2).sequence, 3u);
}

TEST(EventLogType, PreservesTimestampTypeAndMagnitude) {
    EventLog log;
    log.record(SimTime{42}, EventType::BolusDelivered, 3.25, "test detail");

    const EventRecord& r = log.at(0);
    EXPECT_EQ(r.timestamp, SimTime{42});
    EXPECT_EQ(r.type, EventType::BolusDelivered);
    EXPECT_DOUBLE_EQ(r.magnitude, 3.25);
    EXPECT_STREQ(r.detail, "test detail");
}

TEST(EventLogType, RetainsEntriesInOrderOfAppend) {
    EventLog log;
    log.record(SimTime{10}, EventType::AlarmRaised);
    log.record(SimTime{20}, EventType::AlarmAcknowledged);

    EXPECT_EQ(log.at(0).type, EventType::AlarmRaised);
    EXPECT_EQ(log.at(1).type, EventType::AlarmAcknowledged);
}

TEST(EventLogType, CountsAndFindsByType) {
    EventLog log;
    log.record(SimTime{1}, EventType::BolusDelivered, 1.0);
    log.record(SimTime{2}, EventType::BasalDelivered, 0.05);
    log.record(SimTime{3}, EventType::BolusDelivered, 2.0);

    EXPECT_EQ(log.countOf(EventType::BolusDelivered), 2u);
    EXPECT_EQ(log.countOf(EventType::BolusRejected), 0u);

    const EventRecord* last = log.lastOf(EventType::BolusDelivered);
    ASSERT_NE(last, nullptr);
    EXPECT_DOUBLE_EQ(last->magnitude, 2.0);
    EXPECT_EQ(log.lastOf(EventType::BolusRejected), nullptr);
}

/// Every EventType, so the exhaustiveness checks below cannot silently skip a newly added one.
constexpr EventType kAllEventTypes[] = {
    EventType::PumpStarted,
    EventType::ModeChanged,
    EventType::BolusRequested,
    EventType::BolusAuthorized,
    EventType::BolusRejected,
    EventType::BolusDelivered,
    EventType::ExtendedBolusStarted,
    EventType::ExtendedBolusIncrement,
    EventType::ExtendedBolusCompleted,
    EventType::ExtendedBolusCancelled,
    EventType::BasalAuthorized,
    EventType::BasalDelivered,
    EventType::BasalRateChanged,
    EventType::AlarmRaised,
    EventType::AlarmAcknowledged,
    EventType::AlertRaised,
    EventType::AlertCleared,
    EventType::ReservoirFilled,
    EventType::CgmReading,
};

TEST(EventLogType, EveryEventTypeHasADescription) {
    // Guards against a new EventType being added with an empty or missing label.
    for (EventType type : kAllEventTypes) {
        EXPECT_STRNE(describe(type), "");
        EXPECT_STRNE(describe(type), "Unknown event");
    }
}

// --- Classification, consumed by the log viewer -----------------------------------------------

TEST(EventClassification, EveryEventTypeIsAttributedToACollaborator) {
    for (EventType type : kAllEventTypes) {
        EXPECT_STRNE(describeSource(type), "");
        EXPECT_STRNE(describeSource(type), "Unknown") << "unattributed: " << describe(type);
    }
}

TEST(EventClassification, EveryEventTypeHasAnOutcomeLabel) {
    for (EventType type : kAllEventTypes) {
        EXPECT_STRNE(describeOutcome(type), "");
        EXPECT_STRNE(describeOutcome(type), "UNKNOWN") << "unlabelled: " << describe(type);
    }
}

TEST(EventClassification, AttributesEachDeliveryStageToTheRightCollaborator) {
    // Authorization and delivery are separate stages by separate collaborators. That separation is
    // the whole point of writing the intent before the action, so the log must not blur it.
    EXPECT_STREQ(describeSource(EventType::BolusAuthorized), "SafetyMonitor");
    EXPECT_STREQ(describeSource(EventType::BolusRejected), "SafetyMonitor");
    EXPECT_STREQ(describeSource(EventType::BolusDelivered), "Motor");
    EXPECT_STREQ(describeSource(EventType::BasalDelivered), "Motor");
    EXPECT_STREQ(describeSource(EventType::ModeChanged), "PumpStateMachine");
    EXPECT_STREQ(describeSource(EventType::CgmReading), "CGMLink");
    EXPECT_STREQ(describeSource(EventType::AlarmRaised), "AlarmManager");
}

TEST(EventClassification, OutcomeLabelsDistinguishAuthorizationFromDelivery) {
    EXPECT_STREQ(describeOutcome(EventType::BolusAuthorized), "PASS");
    EXPECT_STREQ(describeOutcome(EventType::BolusDelivered), "DELIVERED");
    EXPECT_STREQ(describeOutcome(EventType::BolusRejected), "REJECTED");
}

TEST(EventClassification, ARefusalIsNeverTonedAsSuccess) {
    // SAFETY: a refused dose must not be able to render in the same tone as a delivered one.
    EXPECT_EQ(toneOf(EventType::BolusRejected), EventTone::Alarm);
    EXPECT_EQ(toneOf(EventType::AlarmRaised), EventTone::Alarm);
    EXPECT_EQ(toneOf(EventType::AlertRaised), EventTone::Alert);
    EXPECT_EQ(toneOf(EventType::BolusDelivered), EventTone::Good);
    EXPECT_EQ(toneOf(EventType::CgmReading), EventTone::Neutral);
}

} // namespace
} // namespace pump
