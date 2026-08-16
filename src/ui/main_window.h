#pragma once

#include "app/pump_controller.h"

#include <QMainWindow>

class QLabel;
class QPushButton;
class QTimer;

namespace pump::ui {

class DeviceFace;
class ConditionCard;
class StateMachinePanel;
class IobPanel;
class BasalPanel;
class EventLogPanel;

/// The engineering console: the device under test on the left, instrumented from the same run on
/// the right.
///
/// SAFETY: presentation only. Every user intent is forwarded to `app::PumpController`, which puts
/// it through `SafetyMonitor` before anything can reach the motor. Nothing here computes a dose or
/// decides whether one is permitted — it renders what the controller reports, and surfaces
/// refusals verbatim rather than interpreting them.
class MainWindow : public QMainWindow {
    Q_OBJECT

  public:
    explicit MainWindow(app::PumpController& controller, QWidget* parent = nullptr);

  private slots:
    void onTick();
    void openBolusWizard();
    void openDeviceMenu();
    void openInjectMenu();
    void stepOnce();
    void forceFault();
    void togglePaused();
    void acknowledgeAlarms();

  private:
    QWidget* buildSafetyStrip();
    QWidget* buildChrome();
    QWidget* buildDeviceColumn();
    QWidget* buildInstrumentColumn();
    void refresh();

    app::PumpController& controller_;
    QTimer* timer_;
    bool paused_ = false;

    QLabel* clockLabel_;
    QLabel* runStateLabel_;
    QPushButton* pauseButton_;
    QPushButton* injectButton_;

    DeviceFace* deviceFace_;
    ConditionCard* conditionCard_;
    StateMachinePanel* statePanel_;
    IobPanel* iobPanel_;
    BasalPanel* basalPanel_;
    EventLogPanel* eventPanel_;
};

} // namespace pump::ui
