# Insulin Pump Simulator

> ## ⚠️ SIMULATION ONLY — NOT FOR CLINICAL USE
>
> This software is a desktop **simulation**. It is not a medical device. It has never undergone
> verification and validation, regulatory review, or clinical evaluation. It must never be
> connected to physical hardware, and it must never be used to inform a therapy decision.
> Nothing in this repository is medical advice.

A desktop simulation of an ambulatory insulin pump — modeled on the behaviour of t:slim X2 /
MiniMed 780G class devices — driven by a simulated patient physiology model.

The purpose of this repository is to demonstrate **safety-critical embedded software engineering
practice** in a domain where a defect is a patient injury: explicit state machines, bounded
arithmetic, deterministic behaviour, fail-safe defaults, and traceable requirements.

Device behaviour is modeled from published clinical literature and publicly available user
manuals only. No manufacturer's proprietary specification, device firmware, or real patient data
is present in this repository.

## Build

Requires CMake ≥ 3.20, a C++17 compiler, and (optionally) Qt 6.2+ for the GUI.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DBUILD_TESTING=ON
cmake --build build -j
ctest --test-dir build --output-on-failure
./build/bin/pump_sim                      # GUI
./build/bin/pump_sim --headless --hours 24   # no GUI, prints a summary
```

On macOS with Homebrew Qt, add `-DCMAKE_PREFIX_PATH=/opt/homebrew/opt/qt` to the configure step.

The GUI is optional. `-DPUMP_BUILD_GUI=OFF` builds the core and the full test suite with no Qt
dependency at all; the build also degrades to headless automatically if Qt 6 is not found.

Static analysis (clang-format and cppcheck, non-zero exit on any finding):

```bash
./scripts/analyze.sh
```

## Architecture

```
src/
├── core/          Pure logic. No Qt, no I/O, no wall clock. Unit-testable in isolation.
│   ├── units/         Strong types: Units, MgPerDl, Grams, Minutes, UnitsPerHour, ICR, CF
│   ├── util/          Result<T, Error> — the error channel; core throws no exceptions
│   ├── time/          IClock, SimTime, TimeOfDay
│   ├── log/           Append-only event log
│   ├── state/         PumpStateMachine — Manual | AutomatedDelivery | Suspended
│   ├── safety/        SafetyMonitor, AlarmManager, DeliveryTicket
│   └── delivery/      BasalScheduler, IOBTracker, BolusCalculator, ExtendedBolus
├── hal/           Simulated hardware behind interfaces: battery, reservoir, motor, CGM
├── app/           Composition root and the PumpController facade
└── ui/            Qt widgets. Presentation only — zero therapy logic.
```

The dependency rule is one-directional: `ui → app → core → units`. `core` never includes Qt,
never reads the wall clock, and never touches the filesystem. Time enters through an injected
`IClock`; randomness enters through an injected seed.

## Safety design

Three mechanisms are worth pointing out, because they are enforced by the compiler rather than by
convention:

**Naked numerics for clinical quantities do not compile.** `deliverBolus(3.5)` is rejected;
`deliverBolus(Units{3.5})` is required. Dimensional operators make the bolus formula itself
unit-checked — `Grams / GramsPerUnit` yields `Units`, and no other combination type-checks.
Unit confusion is the classic insulin pump defect class.

**Delivery cannot bypass the safety monitor.** `IMotor::deliver()` requires a `DeliveryTicket`,
whose constructor is private to `SafetyMonitor`. No code outside the monitor can manufacture one,
so a path to the motor that skips the limit checks is a compile error, not a review finding.

**Unhandled states do not compile.** State dispatch is an exhaustive `switch` with no `default:`
case, built with `-Wswitch-enum -Werror`. Adding a state breaks the build at every site that must
handle it.

Beyond that: the pump fails safe (any ambiguous or unhandled condition suspends delivery and
raises an alarm — never "keep delivering"); computed doses are clamped and rejected rather than
wrapped, with NaN, infinity, and negative results treated as hard errors; the event log is
append-only and written *before* the action it records; and alarms (requiring acknowledgement)
are kept distinct from alerts (which do not).

## Testing

```bash
ctest --test-dir build --output-on-failure
```

Every safety limit has a test proving the limit **rejects**, not merely that the happy path
works. Boundary conditions are covered explicitly: dose exactly at maximum, zero reservoir, IOB
exceeding the correction, DIA edges, and the midnight basal-segment boundary. Tests are
deterministic — a flaky test here is treated as a defect in the code under test.

## Status

- [x] Strong-typed quantities, `Result` error channel, injected clock
- [x] Append-only event log, alarm/alert manager
- [x] Pump state machine (Manual / AutomatedDelivery / Suspended)
- [x] Safety monitor and the `DeliveryTicket` choke point
- [x] Basal scheduling, IOB tracking, bolus calculator, extended bolus
- [x] Simulated HAL: battery, reservoir, motor, occlusion detection
- [x] Qt manual-mode GUI
- [ ] Patient physiology model (CGM is currently a scripted placeholder)
- [ ] Closed-loop controller tuning
- [ ] Predictive low-glucose suspend
- [ ] SQLite persistence, event log viewer + CSV export
- [ ] Requirements traceability matrix (`docs/traceability.md`)
