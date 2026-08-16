#pragma once

#include "core/time/clock.h"

#include <cstddef>
#include <cstdint>
#include <vector>

namespace pump {

enum class EventType {
    PumpStarted,
    ModeChanged,

    // Delivery. Note that "Requested" and "Authorized" are distinct: the authorization record is
    // written before the motor is commanded, so an interrupted delivery still leaves evidence.
    BolusRequested,
    BolusAuthorized,
    BolusRejected,
    BolusDelivered,
    ExtendedBolusStarted,
    ExtendedBolusIncrement,
    ExtendedBolusCompleted,
    ExtendedBolusCancelled,
    BasalAuthorized,
    BasalDelivered,
    BasalRateChanged,

    // Conditions
    AlarmRaised,
    AlarmAcknowledged,
    AlertRaised,
    AlertCleared,

    ReservoirFilled,
    CgmReading,
};

const char* describe(EventType type) noexcept;

/// Which collaborator produced the record — "SafetyMonitor", "AlarmManager", "CGMLink", and so on.
///
/// SAFETY: this belongs here rather than in the log viewer because it is a property of the event,
/// not a rendering decision. A viewer that decided for itself where records came from would be a
/// second, silently diverging account of the device's own history.
const char* describeSource(EventType type) noexcept;

/// Short outcome label for a record — "PASS", "REJECTED", "DELIVERED".
const char* describeOutcome(EventType type) noexcept;

/// How significant a record is. Presentation layers map this onto colour; nothing in `core` knows
/// what colour anything is.
enum class EventTone {
    Neutral,
    Good,
    Alert,
    Alarm,
};

EventTone toneOf(EventType type) noexcept;

/// One line of the device history.
///
/// `magnitude` is dimensionless on purpose: the log is a serialization boundary, and which
/// dimension it carries is implied by `type` (Units for delivery events, mg/dL for a CGM
/// reading, and so on). Dimensional safety applies to computation, not to the audit trail.
struct EventRecord {
    std::uint64_t sequence = 0;
    SimTime timestamp;
    EventType type = EventType::PumpStarted;
    double magnitude = 0.0;
    const char* detail = nullptr;
};

/// Append-only sink for device history.
///
/// SAFETY: there is deliberately no update, no delete, and no rewind in this interface.
/// Reconstructing what the device actually did is a regulatory expectation, so the log is
/// write-once by construction rather than by convention.
class IEventSink {
  public:
    virtual ~IEventSink() = default;

    virtual void append(const EventRecord& record) = 0;

    /// Convenience wrapper; sequence numbering is the sink's responsibility.
    void record(SimTime at, EventType type, double magnitude = 0.0, const char* detail = nullptr) {
        EventRecord r;
        r.timestamp = at;
        r.type = type;
        r.magnitude = magnitude;
        r.detail = detail;
        append(r);
    }
};

/// In-memory event log. The SQLite-backed sink will implement the same interface.
class EventLog final : public IEventSink {
  public:
    void append(const EventRecord& record) override {
        EventRecord stored = record;
        stored.sequence = next_++;
        records_.push_back(stored);
    }

    std::size_t size() const noexcept { return records_.size(); }

    const EventRecord& at(std::size_t index) const { return records_.at(index); }

    const std::vector<EventRecord>& records() const noexcept { return records_; }

    /// Number of entries of a given type — the usual shape of an assertion in the tests.
    std::size_t countOf(EventType type) const noexcept;

    /// Most recent entry of a given type, or nullptr.
    const EventRecord* lastOf(EventType type) const noexcept;

  private:
    std::vector<EventRecord> records_;
    std::uint64_t next_ = 1;
};

} // namespace pump
