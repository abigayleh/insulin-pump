#pragma once

#include "app/pump_controller.h"

#include <QWidget>

class QLabel;
class QPushButton;

namespace pump::ui {

class TraceChart;

/// The pump as the wearer would see it: a rendered device body with its own small screen.
///
/// SAFETY: this is a view. It reads `PumpController::status()` and emits intent when a button is
/// pressed; it computes no dose, holds no therapy state, and has no route to the motor. The
/// arithmetic behind every number here happened in `core/` before it arrived.
class DeviceFace : public QWidget {
    Q_OBJECT

  public:
    explicit DeviceFace(app::PumpController& controller, QWidget* parent = nullptr);

    /// Re-reads the controller and repaints. Called on every simulation tick.
    void refresh();

  signals:
    void bolusRequested();
    void menuRequested();

  private:
    QWidget* buildScreen();
    QWidget* buildHardwareButtons();
    void refreshGlucose(const app::PumpStatus& status);
    void refreshTrace(const app::PumpStatus& status);
    void refreshLastBolus();

    app::PumpController& controller_;

    QLabel* clockLabel_;
    QLabel* reservoirLabel_;
    QLabel* batteryLabel_;

    QLabel* glucoseLabel_;
    QLabel* trendLabel_;
    QLabel* glucoseFootnote_;
    TraceChart* trace_;

    QWidget* modeTile_;
    QLabel* modeLabel_;
    QLabel* modeRateLabel_;

    QLabel* iobLabel_;
    QLabel* lastBolusLabel_;

    QPushButton* bolusButton_;
    QPushButton* menuButton_;
};

} // namespace pump::ui
