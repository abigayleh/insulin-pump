#include "core/safety/alarm_manager.h"

#include <gtest/gtest.h>

namespace pump {
namespace {

class AlarmManagerTest : public ::testing::Test {
  protected:
    EventLog log;
    AlarmManager alarms{log};
};

TEST_F(AlarmManagerTest, ClassifiesEveryConditionAsAlarmOrAlert) {
    EXPECT_EQ(severityOf(AlarmCode::LowReservoir), Severity::Alert);
    EXPECT_EQ(severityOf(AlarmCode::LowBattery), Severity::Alert);
    EXPECT_EQ(severityOf(AlarmCode::CgmSignalLoss), Severity::Alert);

    EXPECT_EQ(severityOf(AlarmCode::ReservoirEmpty), Severity::Alarm);
    EXPECT_EQ(severityOf(AlarmCode::BatteryDepleted), Severity::Alarm);
    EXPECT_EQ(severityOf(AlarmCode::Occlusion), Severity::Alarm);
    EXPECT_EQ(severityOf(AlarmCode::CriticalLowGlucose), Severity::Alarm);
    EXPECT_EQ(severityOf(AlarmCode::DeliveryFault), Severity::Alarm);
}

TEST_F(AlarmManagerTest, StartsWithNothingActive) {
    EXPECT_FALSE(alarms.hasUnacknowledgedAlarm());
    EXPECT_FALSE(alarms.hasActiveAlarm());
    EXPECT_TRUE(alarms.active().empty());
}

TEST_F(AlarmManagerTest, RaisingAnAlarmLatchesItAndLogsIt) {
    alarms.raise(AlarmCode::Occlusion, SimTime{10});

    EXPECT_TRUE(alarms.isActive(AlarmCode::Occlusion));
    EXPECT_TRUE(alarms.hasUnacknowledgedAlarm());
    EXPECT_EQ(log.countOf(EventType::AlarmRaised), 1u);
    EXPECT_EQ(log.countOf(EventType::AlertRaised), 0u);
}

TEST_F(AlarmManagerTest, RaisingAnAlertDoesNotLatchDelivery) {
    alarms.raise(AlarmCode::LowReservoir, SimTime{10});

    EXPECT_TRUE(alarms.isActive(AlarmCode::LowReservoir));
    EXPECT_FALSE(alarms.hasUnacknowledgedAlarm());
    EXPECT_FALSE(alarms.hasActiveAlarm());
    EXPECT_EQ(log.countOf(EventType::AlertRaised), 1u);
}

TEST_F(AlarmManagerTest, RaisingTheSameConditionTwiceDoesNotStack) {
    alarms.raise(AlarmCode::Occlusion, SimTime{10});
    alarms.raise(AlarmCode::Occlusion, SimTime{20});

    EXPECT_EQ(alarms.active().size(), 1u);
    EXPECT_EQ(log.countOf(EventType::AlarmRaised), 1u);
}

TEST_F(AlarmManagerTest, AcknowledgingClearsTheLatchButKeepsTheCondition) {
    alarms.raise(AlarmCode::Occlusion, SimTime{10});
    ASSERT_TRUE(alarms.acknowledge(AlarmCode::Occlusion, SimTime{15}).isOk());

    EXPECT_FALSE(alarms.hasUnacknowledgedAlarm());
    EXPECT_TRUE(alarms.hasActiveAlarm()); // Still present until explicitly cleared.
    EXPECT_TRUE(alarms.isActive(AlarmCode::Occlusion));
    EXPECT_EQ(log.countOf(EventType::AlarmAcknowledged), 1u);
}

TEST_F(AlarmManagerTest, AcknowledgingTwiceLogsOnce) {
    alarms.raise(AlarmCode::Occlusion, SimTime{10});
    ASSERT_TRUE(alarms.acknowledge(AlarmCode::Occlusion, SimTime{15}).isOk());
    ASSERT_TRUE(alarms.acknowledge(AlarmCode::Occlusion, SimTime{16}).isOk());

    EXPECT_EQ(log.countOf(EventType::AlarmAcknowledged), 1u);
}

TEST_F(AlarmManagerTest, AcknowledgingSomethingInactiveIsRejected) {
    const Status result = alarms.acknowledge(AlarmCode::Occlusion, SimTime{5});
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::NotFound);
}

// --- The rejection cases that matter ---------------------------------------------------------

TEST_F(AlarmManagerTest, AnUnacknowledgedAlarmCannotBeCleared) {
    // SAFETY: a transient fault must not be able to erase its own evidence and quietly
    // re-enable delivery before the user has seen it.
    alarms.raise(AlarmCode::Occlusion, SimTime{10});

    const Status result = alarms.clear(AlarmCode::Occlusion, SimTime{11});
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::AlarmActive);
    EXPECT_TRUE(alarms.isActive(AlarmCode::Occlusion));
    EXPECT_TRUE(alarms.hasUnacknowledgedAlarm());
}

TEST_F(AlarmManagerTest, AnAcknowledgedAlarmCanBeCleared) {
    alarms.raise(AlarmCode::Occlusion, SimTime{10});
    ASSERT_TRUE(alarms.acknowledge(AlarmCode::Occlusion, SimTime{15}).isOk());
    ASSERT_TRUE(alarms.clear(AlarmCode::Occlusion, SimTime{20}).isOk());

    EXPECT_FALSE(alarms.isActive(AlarmCode::Occlusion));
    EXPECT_FALSE(alarms.hasActiveAlarm());
}

TEST_F(AlarmManagerTest, AnAlertClearsWithoutAcknowledgement) {
    alarms.raise(AlarmCode::LowBattery, SimTime{10});
    ASSERT_TRUE(alarms.clear(AlarmCode::LowBattery, SimTime{20}).isOk());

    EXPECT_FALSE(alarms.isActive(AlarmCode::LowBattery));
    EXPECT_EQ(log.countOf(EventType::AlertCleared), 1u);
}

TEST_F(AlarmManagerTest, ClearingSomethingInactiveIsRejected) {
    const Status result = alarms.clear(AlarmCode::LowBattery, SimTime{5});
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::NotFound);
}

TEST_F(AlarmManagerTest, AlertsDoNotMaskAnActiveAlarm) {
    alarms.raise(AlarmCode::LowBattery, SimTime{1});
    alarms.raise(AlarmCode::Occlusion, SimTime{2});
    ASSERT_TRUE(alarms.clear(AlarmCode::LowBattery, SimTime{3}).isOk());

    EXPECT_TRUE(alarms.hasUnacknowledgedAlarm());
    EXPECT_EQ(alarms.active().size(), 1u);
}

} // namespace
} // namespace pump
