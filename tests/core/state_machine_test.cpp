#include "core/state/pump_state_machine.h"

#include <gtest/gtest.h>

namespace pump {
namespace {

class StateMachineTest : public ::testing::Test {
  protected:
    EventLog log;
    PumpStateMachine machine{log};

    /// Brings the pump up into Manual, which is where most cases start.
    void boot() {
        ASSERT_TRUE(machine.handle(ModeEvent::SelfTestPassed, SimTime{0}).isOk());
        ASSERT_EQ(machine.mode(), Mode::Manual);
    }
};

TEST_F(StateMachineTest, StartsInStartupAndDoesNotDeliver) {
    EXPECT_EQ(machine.mode(), Mode::Startup);
    EXPECT_FALSE(machine.deliveryPermitted());
}

TEST_F(StateMachineTest, SelfTestPassMovesToManual) {
    ASSERT_TRUE(machine.handle(ModeEvent::SelfTestPassed, SimTime{0}).isOk());
    EXPECT_EQ(machine.mode(), Mode::Manual);
    EXPECT_TRUE(machine.deliveryPermitted());
    EXPECT_EQ(log.countOf(EventType::ModeChanged), 1u);
}

TEST_F(StateMachineTest, SelfTestFailureSuspends) {
    // SAFETY: a pump that cannot verify itself does not deliver.
    ASSERT_TRUE(machine.handle(ModeEvent::SelfTestFailed, SimTime{0}).isOk());
    EXPECT_EQ(machine.mode(), Mode::Suspended);
    EXPECT_FALSE(machine.deliveryPermitted());
}

TEST_F(StateMachineTest, UserActionsBeforeSelfTestAreRejected) {
    for (ModeEvent e : {ModeEvent::UserSelectedManual, ModeEvent::UserSelectedAutomated,
                        ModeEvent::UserSuspended, ModeEvent::UserResumed}) {
        const auto result = machine.handle(e, SimTime{0});
        ASSERT_FALSE(result.isOk()) << "event " << describe(e) << " should not be accepted";
        EXPECT_EQ(result.error().code(), ErrorCode::InvalidTransition);
        EXPECT_EQ(machine.mode(), Mode::Startup);
    }
}

TEST_F(StateMachineTest, SwitchesBetweenManualAndAutomated) {
    boot();
    ASSERT_TRUE(machine.handle(ModeEvent::UserSelectedAutomated, SimTime{1}).isOk());
    EXPECT_EQ(machine.mode(), Mode::AutomatedDelivery);
    EXPECT_TRUE(machine.deliveryPermitted());

    ASSERT_TRUE(machine.handle(ModeEvent::UserSelectedManual, SimTime{2}).isOk());
    EXPECT_EQ(machine.mode(), Mode::Manual);
}

TEST_F(StateMachineTest, ReselectingTheCurrentModeIsIdempotentAndLogsNothing) {
    boot();
    const std::size_t before = log.countOf(EventType::ModeChanged);
    ASSERT_TRUE(machine.handle(ModeEvent::UserSelectedManual, SimTime{1}).isOk());

    EXPECT_EQ(machine.mode(), Mode::Manual);
    EXPECT_EQ(log.countOf(EventType::ModeChanged), before);
}

TEST_F(StateMachineTest, UserSuspendStopsDelivery) {
    boot();
    ASSERT_TRUE(machine.handle(ModeEvent::UserSuspended, SimTime{1}).isOk());
    EXPECT_EQ(machine.mode(), Mode::Suspended);
    EXPECT_FALSE(machine.deliveryPermitted());
}

TEST_F(StateMachineTest, ResumeReturnsToTheModeThatWasRunning) {
    boot();
    ASSERT_TRUE(machine.handle(ModeEvent::UserSelectedAutomated, SimTime{1}).isOk());
    ASSERT_TRUE(machine.handle(ModeEvent::UserSuspended, SimTime{2}).isOk());
    ASSERT_TRUE(machine.handle(ModeEvent::UserResumed, SimTime{3}).isOk());

    EXPECT_EQ(machine.mode(), Mode::AutomatedDelivery);
}

TEST_F(StateMachineTest, ModeSelectedWhileSuspendedRepointsResumeWithoutDelivering) {
    boot();
    ASSERT_TRUE(machine.handle(ModeEvent::UserSuspended, SimTime{1}).isOk());
    ASSERT_TRUE(machine.handle(ModeEvent::UserSelectedAutomated, SimTime{2}).isOk());

    // Choosing a mode is not the same as resuming.
    EXPECT_EQ(machine.mode(), Mode::Suspended);
    EXPECT_FALSE(machine.deliveryPermitted());

    ASSERT_TRUE(machine.handle(ModeEvent::UserResumed, SimTime{3}).isOk());
    EXPECT_EQ(machine.mode(), Mode::AutomatedDelivery);
}

TEST_F(StateMachineTest, ResumingWhileAlreadyDeliveringIsRejected) {
    boot();
    const auto result = machine.handle(ModeEvent::UserResumed, SimTime{1});
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::InvalidTransition);
}

// --- Fail-safe behaviour ---------------------------------------------------------------------

TEST_F(StateMachineTest, AnAlarmSuspendsFromEveryMode) {
    // SAFETY: this is the fail-safe rule. There is no mode from which an alarm leaves the pump
    // delivering.
    for (Mode start : {Mode::Startup, Mode::Manual, Mode::AutomatedDelivery}) {
        EventLog freshLog;
        PumpStateMachine fresh{freshLog};

        if (start != Mode::Startup) {
            ASSERT_TRUE(fresh.handle(ModeEvent::SelfTestPassed, SimTime{0}).isOk());
        }
        if (start == Mode::AutomatedDelivery) {
            ASSERT_TRUE(fresh.handle(ModeEvent::UserSelectedAutomated, SimTime{1}).isOk());
        }
        ASSERT_EQ(fresh.mode(), start);

        ASSERT_TRUE(fresh.handle(ModeEvent::AlarmRaised, SimTime{2}).isOk());
        EXPECT_EQ(fresh.mode(), Mode::Suspended);
        EXPECT_FALSE(fresh.deliveryPermitted());
        EXPECT_TRUE(fresh.alarmLatched());
    }
}

TEST_F(StateMachineTest, ResumeIsRejectedWhileAnAlarmIsLatched) {
    boot();
    ASSERT_TRUE(machine.handle(ModeEvent::AlarmRaised, SimTime{1}).isOk());

    const auto result = machine.handle(ModeEvent::UserResumed, SimTime{2});
    ASSERT_FALSE(result.isOk());
    EXPECT_EQ(result.error().code(), ErrorCode::AlarmActive);
    EXPECT_EQ(machine.mode(), Mode::Suspended);
    EXPECT_FALSE(machine.deliveryPermitted());
}

TEST_F(StateMachineTest, AcknowledgingAnAlarmDoesNotItselfResumeDelivery) {
    // SAFETY: silencing an alarm is not the same as making the pump safe. Delivery restarts only
    // on a separate, explicit user action.
    boot();
    ASSERT_TRUE(machine.handle(ModeEvent::AlarmRaised, SimTime{1}).isOk());
    ASSERT_TRUE(machine.handle(ModeEvent::AllAlarmsAcknowledged, SimTime{2}).isOk());

    EXPECT_EQ(machine.mode(), Mode::Suspended);
    EXPECT_FALSE(machine.deliveryPermitted());
    EXPECT_FALSE(machine.alarmLatched());
}

TEST_F(StateMachineTest, ResumeSucceedsOnceTheAlarmIsAcknowledged) {
    boot();
    ASSERT_TRUE(machine.handle(ModeEvent::AlarmRaised, SimTime{1}).isOk());
    ASSERT_TRUE(machine.handle(ModeEvent::AllAlarmsAcknowledged, SimTime{2}).isOk());
    ASSERT_TRUE(machine.handle(ModeEvent::UserResumed, SimTime{3}).isOk());

    EXPECT_EQ(machine.mode(), Mode::Manual);
    EXPECT_TRUE(machine.deliveryPermitted());
}

TEST_F(StateMachineTest, ASecondAlarmRelatchesAfterAcknowledgement) {
    boot();
    ASSERT_TRUE(machine.handle(ModeEvent::AlarmRaised, SimTime{1}).isOk());
    ASSERT_TRUE(machine.handle(ModeEvent::AllAlarmsAcknowledged, SimTime{2}).isOk());
    ASSERT_TRUE(machine.handle(ModeEvent::AlarmRaised, SimTime{3}).isOk());

    EXPECT_TRUE(machine.alarmLatched());
    EXPECT_FALSE(machine.handle(ModeEvent::UserResumed, SimTime{4}).isOk());
}

TEST_F(StateMachineTest, SuspendingWhileSuspendedDoesNotLoseTheResumeTarget) {
    boot();
    ASSERT_TRUE(machine.handle(ModeEvent::UserSelectedAutomated, SimTime{1}).isOk());
    ASSERT_TRUE(machine.handle(ModeEvent::UserSuspended, SimTime{2}).isOk());
    ASSERT_TRUE(machine.handle(ModeEvent::UserSuspended, SimTime{3}).isOk());
    ASSERT_TRUE(machine.handle(ModeEvent::UserResumed, SimTime{4}).isOk());

    EXPECT_EQ(machine.mode(), Mode::AutomatedDelivery);
}

TEST_F(StateMachineTest, EveryModeAndEventHasADescription) {
    for (Mode m : {Mode::Startup, Mode::Manual, Mode::AutomatedDelivery, Mode::Suspended}) {
        EXPECT_STRNE(describe(m), "Unknown mode");
    }
    for (ModeEvent e :
         {ModeEvent::SelfTestPassed, ModeEvent::SelfTestFailed, ModeEvent::UserSelectedManual,
          ModeEvent::UserSelectedAutomated, ModeEvent::UserSuspended, ModeEvent::UserResumed,
          ModeEvent::AlarmRaised, ModeEvent::AllAlarmsAcknowledged}) {
        EXPECT_STRNE(describe(e), "Unknown event");
    }
}

} // namespace
} // namespace pump
