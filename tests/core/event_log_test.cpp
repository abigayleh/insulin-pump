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

TEST(EventLogType, EveryEventTypeHasADescription) {
    // Guards against a new EventType being added with an empty or missing label.
    const EventType all[] = {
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
    for (EventType type : all) {
        EXPECT_STRNE(describe(type), "");
        EXPECT_STRNE(describe(type), "Unknown event");
    }
}

} // namespace
} // namespace pump
