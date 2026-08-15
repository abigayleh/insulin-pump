#pragma once

namespace pump {

/// Unrecoverable programming error: report and halt.
///
/// SAFETY: this is deliberately *not* compiled out by NDEBUG. A contract violation in the
/// delivery path means our reasoning about the code is wrong, and continuing to deliver insulin
/// on a broken assumption is the worst available outcome. On real hardware this is where the
/// watchdog would reset the device into its safe (suspended) state.
[[noreturn]] void panic(const char* what) noexcept;

} // namespace pump

#define PUMP_ENSURE(cond, msg) ((cond) ? void(0) : ::pump::panic(msg))
