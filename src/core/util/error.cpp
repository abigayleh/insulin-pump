#include "core/util/error.h"

namespace pump {

const char* describe(ErrorCode code) noexcept {
    // No `default:` case — a new ErrorCode must be given a message before this compiles.
    switch (code) {
    case ErrorCode::NotFinite:
        return "Value is not finite";
    case ErrorCode::Negative:
        return "Value is negative";
    case ErrorCode::OutOfRange:
        return "Value is outside the permitted range";
    case ErrorCode::ExceedsMaxBolus:
        return "Dose exceeds the maximum permitted single bolus";
    case ErrorCode::ExceedsMaxBasalRate:
        return "Rate exceeds the maximum permitted basal rate";
    case ErrorCode::ExceedsHourlyLimit:
        return "Dose would exceed the maximum insulin permitted in one hour";
    case ErrorCode::ExceedsDailyLimit:
        return "Dose would exceed the maximum insulin permitted in one day";
    case ErrorCode::BolusTooSoon:
        return "Minimum interval since the previous bolus has not elapsed";
    case ErrorCode::InsufficientReservoir:
        return "Reservoir does not hold enough insulin for this dose";
    case ErrorCode::DeliveryNotPermitted:
        return "Delivery is not permitted in the current pump state";
    case ErrorCode::InvalidTransition:
        return "Requested state transition is not valid from the current state";
    case ErrorCode::AlarmActive:
        return "An unacknowledged alarm is active";
    case ErrorCode::AlreadyInProgress:
        return "An operation of this kind is already in progress";
    case ErrorCode::InvalidBasalProfile:
        return "Basal profile does not cover exactly 24 hours without gaps or overlaps";
    case ErrorCode::InvalidTherapySettings:
        return "Therapy settings are missing or not internally consistent";
    case ErrorCode::NotFound:
        return "No matching item";
    }
    return "Unknown error";
}

} // namespace pump
