#include "app/pump_controller.h"

#include <cstdio>
#include <cstring>
#include <stdexcept>

#ifdef PUMP_GUI_ENABLED
#include "ui/main_window.h"
#include "ui/theme.h"

#include <QApplication>
#endif

namespace {

using namespace pump;

constexpr const char* kDisclaimer =
    "SIMULATION ONLY - NOT A MEDICAL DEVICE.\n"
    "This program has not been verified, validated, or reviewed by any regulator. It must never\n"
    "be connected to hardware or used to inform a therapy decision.\n";

/// Overnight lower, daytime higher, evening lower again.
BasalProfile defaultBasalProfile() {
    // Exceptions are permitted in main(); core itself never throws.
    auto midnight = TimeOfDay::of(0, 0);
    auto morning = TimeOfDay::of(6, 0);
    auto evening = TimeOfDay::of(22, 0);
    if (!midnight.isOk() || !morning.isOk() || !evening.isOk()) {
        throw std::runtime_error("Default basal profile has an invalid segment start");
    }

    auto profile = BasalProfile::create({
        BasalSegment{midnight.value(), UnitsPerHour{0.75}},
        BasalSegment{morning.value(), UnitsPerHour{1.10}},
        BasalSegment{evening.value(), UnitsPerHour{0.85}},
    });
    if (!profile.isOk()) {
        throw std::runtime_error(profile.error().message());
    }
    return std::move(profile).take();
}

/// Runs the simulation with no GUI and prints a summary. Also the mode the binary falls back to
/// when built without Qt.
int runHeadless(app::PumpController& controller, std::int64_t hours) {
    std::printf("%s\n", kDisclaimer);
    std::printf("Running %lld simulated hours...\n\n", static_cast<long long>(hours));

    for (std::int64_t i = 0; i < hours * 12; ++i) {
        controller.tick(Minutes{5});
    }

    const app::PumpStatus status = controller.status();
    std::printf("Mode              : %s\n", describe(status.mode));
    std::printf("Glucose           : %.0f mg/dL%s\n", status.glucose.count(),
                status.glucoseValid ? "" : " (no signal)");
    std::printf("Insulin on board  : %.2f U\n", status.iob.count());
    std::printf("Active basal      : %.2f U/h\n", status.activeBasalRate.count());
    std::printf("Reservoir         : %.1f U of %.0f U\n", status.reservoirRemaining.count(),
                status.reservoirCapacity.count());
    std::printf("Battery           : %.0f %%\n", status.batteryFraction * 100.0);
    std::printf("Events logged     : %zu\n", controller.log().size());
    std::printf("  basal delivered : %zu\n", controller.log().countOf(EventType::BasalDelivered));
    std::printf("  rejections      : %zu\n", controller.log().countOf(EventType::BolusRejected));
    return 0;
}

} // namespace

int main(int argc, char* argv[]) {
    bool headless = false;
    std::int64_t hours = 24;

    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--headless") == 0) {
            headless = true;
        } else if (std::strcmp(argv[i], "--hours") == 0 && i + 1 < argc) {
            hours = std::atoll(argv[++i]);
        }
    }

#ifndef PUMP_GUI_ENABLED
    headless = true;
#endif

    try {
        pump::app::PumpConfiguration config;
        pump::app::PumpController controller(config, defaultBasalProfile());
        controller.start();

        if (headless) {
            return runHeadless(controller, hours > 0 ? hours : 24);
        }

#ifdef PUMP_GUI_ENABLED
        QApplication application(argc, argv);
        application.setStyleSheet(pump::ui::theme::styleSheet());
        application.setFont(pump::ui::theme::sans(13));
        pump::ui::MainWindow window(controller);
        window.show();
        return QApplication::exec();
#else
        return 0;
#endif
    } catch (const std::exception& e) {
        std::fprintf(stderr, "Failed to start: %s\n", e.what());
        return 1;
    }
}
